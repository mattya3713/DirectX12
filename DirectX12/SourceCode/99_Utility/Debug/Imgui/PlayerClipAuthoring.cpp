#include "PlayerClipAuthoring.h"

#if _DEBUG
#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <stdexcept>

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/30_Asset/RuntimeFormat/RuntimeFormatIO.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/AnimationPlayback.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "ImGuiManager.h"

namespace
{
	constexpr int CLIP_FPS{ 60 };
	constexpr int LAST_FRAME{ 60 };
	constexpr auto CLIP_PREFIX{ "player__" };
}

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/12/08.
* @brief     : 回転キーの編集前後を記録する.
* @pattern   : Command.
**********************************************************************************/
class PlayerClipAuthoring::EditKeysCommand final : public IEditorCommand
{
public:
	EditKeysCommand(PlayerClipAuthoring& Editor, Tracks Before, Tracks After)
		: m_Editor { Editor }
		, m_Before { std::move(Before) }
		, m_After  { std::move(After) }
	{
	}

	void Execute() override { m_Editor.m_Tracks = m_After; }
	void Undo() override { m_Editor.m_Tracks = m_Before; }
	const char* GetLabel() const override { return "Edit pose key"; }

private:
	PlayerClipAuthoring& m_Editor; // クリップを所有するエディター.
	Tracks m_Before;               // 操作前のキー.
	Tracks m_After;                // 操作後のキー.
};

// 初期化.
PlayerClipAuthoring::PlayerClipAuthoring(std::filesystem::path OutputDirectory)
	: m_OutputDirectory { std::move(OutputDirectory) }
	, m_Tracks           {}
	, m_Commands         {}
	, m_Name             { "new_motion" }
	, m_Status           {}
	, m_LoadedName       {}
	, m_EntryWorld       {}
	, m_Adjustment       {}
	, m_Frame            { 0.0f }
	, m_LoadedLastFrame  { 0.0f }
	, m_Bone             { 0 }
	, m_SelectedKey      { -1 }
	, m_MoveFrame        { 0 }
	, m_PickedBone       { -1 }
	, m_IsOpen           { false }
	, m_IsPlaying        { false }
	, m_ShowSkeleton     { true }
{
}

// 編集画面へ入る.
void PlayerClipAuthoring::Open(MmdlActor& Actor)
{
	m_IsOpen = true;
	DirectX::XMStoreFloat4x4(&m_EntryWorld, Actor.GetEditorWorldMatrix());
	const float height{ Actor.GetLocalHeight() };
	const float scale{ height > 0.0001f ? std::clamp(2.0f / height, 0.1f, 100.0f) : 1.0f };
	Actor.SetWorldMatrix(DirectX::XMMatrixScaling(scale, scale, scale) * DirectX::XMMatrixRotationY(DirectX::XM_PIDIV2));
	ApplyPlayback(Actor);
}

// プレビュー用クリップと補正を解除する.
void PlayerClipAuthoring::Close(MmdlActor& Actor)
{
	m_IsOpen = false;
	m_IsPlaying = false;
	m_LoadedName.clear();
	m_PickedBone = -1;
	Actor.SetPreviewPoseModifier(nullptr, nullptr);
	Actor.ClearEditorClip();
	Actor.SetWorldMatrix(DirectX::XMLoadFloat4x4(&m_EntryWorld));
}

// キー編集とプレビューの再生を更新する.
void PlayerClipAuthoring::Update(MmdlActor& Actor)
{
	const auto& skeleton{ Actor.GetEditorSkeleton() };
	if (skeleton.Bones.empty()) { return; }
	if (m_PickedBone >= 0)
	{
		SelectBone(m_PickedBone);
		m_PickedBone = -1;
	}

	const auto* p_viewport{ ImGui::GetMainViewport() };
	const float panel_width{ std::min(360.0f, p_viewport->Size.x * 0.38f) };
	ImGui::SetNextWindowPos({ p_viewport->Pos.x + p_viewport->Size.x - panel_width - 12.0f, p_viewport->Pos.y + 12.0f });
	ImGui::SetNextWindowSize({ panel_width, p_viewport->Size.y - 24.0f });
	constexpr ImGuiWindowFlags PANEL_FLAGS{ ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
		ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings };
	bool open{ true };
	if (ImGui::Begin(IMGUI_JP("クリップを作る"), &open, PANEL_FLAGS))
	{
		if (ImGui::Button(IMGUI_JP("ステート編集へ戻る"))) { open = false; }
		ImGui::SameLine();
		ImGui::Checkbox(IMGUI_JP("骨格"), &m_ShowSkeleton);

		if (m_LoadedName.empty())
		{
			if (ImGui::BeginChild("Bones", { 0.0f, std::max(68.0f, ImGui::GetContentRegionAvail().y * 0.36f) }, true))
			{
				for (int index{ 0 }; index < static_cast<int>(skeleton.Bones.size()); ++index)
				{
					const auto& bone{ skeleton.Bones[index] };
					int depth{ 0 };
					for (int parent{ bone.ParentIndex }; parent >= 0; parent = skeleton.Bones[parent].ParentIndex) { ++depth; }
					ImGui::PushID(index);
					ImGui::SetCursorPosX(ImGui::GetCursorPosX() + static_cast<float>(depth) * 5.0f);
					if (ImGui::Selectable(bone.Name.c_str(), index == m_Bone)) { SelectBone(index); }
					ImGui::PopID();
				}
			}
			ImGui::EndChild();
			ImGui::TextUnformatted(skeleton.Bones[m_Bone].Name.c_str());
			if (ImGui::DragFloat3(IMGUI_JP("調整角度 XYZ"), &m_Adjustment.x, 0.5f, -180.0f, 180.0f,
				"%.1f", ImGuiSliderFlags_AlwaysClamp))
			{
				m_IsPlaying = false;
			}
		}
		DrawTimeline(skeleton);
		DrawFiles(Actor);
	}
	ImGui::End();

	if (!open) { Close(Actor); return; }
	if (m_IsPlaying)
	{
		const float end{ m_LoadedName.empty() ? static_cast<float>(LAST_FRAME) : m_LoadedLastFrame };
		m_Frame = MmdlPlayback::AdvanceTime(m_Frame, end, GameTime::GetDeltaTime() * CLIP_FPS, false);
		if (m_Frame >= end) { m_IsPlaying = false; }
	}
	ApplyPlayback(Actor);
}

// プレビューのボーン階層を描き、クリックした節点を選ぶ.
void PlayerClipAuthoring::DrawSkeleton(const MmdlActor& Actor, const DirectX12& Device)
{
	if (!m_ShowSkeleton) { return; }
	const auto& bones{ Actor.GetEditorSkeleton().Bones };
	const auto model_view_proj{ Actor.GetEditorWorldMatrix() * Device.GetEditorViewProjection() };
	const auto* p_viewport{ ImGui::GetMainViewport() };
	auto* p_draw{ ImGui::GetBackgroundDrawList() };
	const auto mouse{ ImGui::GetMousePos() };
	const bool pick{ m_LoadedName.empty() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
		!ImGui::GetIO().WantCaptureMouse && !ImGui::GetIO().KeyAlt };
	struct Point { ImVec2 Position; bool Visible; };
	std::vector<Point> points(bones.size());

	// 画面奥にあるボーンは投影対象から外す.
	for (std::size_t i{ 0 }; i < bones.size(); ++i)
	{
		DirectX::XMFLOAT3 position{};
		if (!Actor.TryGetBoneModelPosition(bones[i].Name, position)) { continue; }
		const auto clip{ DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&position), model_view_proj) };
		const float w{ DirectX::XMVectorGetW(clip) };
		if (w <= 0.001f) { continue; }
		points[i] = { { p_viewport->Pos.x + (DirectX::XMVectorGetX(clip) / w + 1.0f) * p_viewport->Size.x * 0.5f,
			p_viewport->Pos.y + (1.0f - DirectX::XMVectorGetY(clip) / w) * p_viewport->Size.y * 0.5f }, true };
	}

	float best_distance{ 100.0f };
	for (std::size_t i{ 0 }; i < bones.size(); ++i)
	{
		if (!points[i].Visible) { continue; }
		const auto position{ points[i].Position };
		const int parent{ bones[i].ParentIndex };
		if (parent >= 0 && points[parent].Visible)
		{
			p_draw->AddLine(points[parent].Position, position, IM_COL32(100, 195, 230, 190), 1.0f);
		}
		const bool selected{ static_cast<int>(i) == m_Bone };
		p_draw->AddCircleFilled(position, selected ? 5.0f : 2.5f,
			selected ? IM_COL32(255, 200, 92, 255) : IM_COL32(175, 222, 240, 200));
		if (selected) { p_draw->AddText({position.x + 8.0f, position.y}, IM_COL32_WHITE, bones[i].Name.c_str()); }

		const float dx{ mouse.x - position.x };
		const float dy{ mouse.y - position.y };
		const float distance{ dx * dx + dy * dy };
		if (pick && distance < best_distance)
		{
			best_distance = distance;
			m_PickedBone = static_cast<int>(i);
		}
	}
}

// 編集操作を通し、キーとキー間で全ボーンの位置と軸を照合する.
void PlayerClipAuthoring::RunProbe(MmdlActor& Actor, const std::filesystem::path& Directory)
{
	const auto& skeleton{ Actor.GetEditorSkeleton() };
	m_OutputDirectory = Directory;
	constexpr char PROBE_NAME[]{ "authoring_slash_trial" };
	std::copy_n(PROBE_NAME, sizeof PROBE_NAME, m_Name.begin());
	Open(Actor);

	const auto require = [](bool Condition, const char* Message)
	{
		if (!Condition) { throw std::runtime_error(Message); }
	};
	constexpr const char* ARM[]{ "player_UpperArm_R", "player_Forearm_R", "player_Hand_R" };
	// 直前の姿勢を基準に、構えから横へ斬って刃先を下ろす.
	constexpr DirectX::XMFLOAT3 ADJUSTMENTS[3][3]{
		{{57, 25, -33}, {-13, 36, -44}, {-69, 75, -33}},
		{{-34.2f, 50.4f, -0.5f}, {15.9f, -30.6f, 41.7f}, {53.6f, -106.9f, -50.4f}},
		{{-8.3f, -12.6f, 34.7f}, {26.7f, 7.5f, 1.2f}, {0.7f, -52.9f, -60.8f}}
	};
	for (int pose{ 0 }; pose < 3; ++pose)
	{
		Seek(static_cast<float>(pose * 30));
		for (int joint{ 0 }; joint < 3; ++joint)
		{
			const int index{ skeleton.FindBoneIndex(ARM[joint]) };
			require(index >= 0, "Authoring probe: Player bone missing.");
			SelectBone(index);
			m_Adjustment = ADJUSTMENTS[pose][joint];
			InsertKey(skeleton);
		}
	}
	// 中間キーを更新し、移動・取消・やり直し・削除を同じ経路で確認する.
	Seek(30.0f);
	InsertKey(skeleton);
	require(m_Tracks.at(m_Bone).size() == 3, "Authoring probe: same-time key duplicated.");
	const auto ticks_per_frame{ skeleton.TicksPerSecond / CLIP_FPS };
	m_MoveFrame = 32;
	MoveKey(skeleton);
	require(m_Tracks.at(m_Bone)[1].Time == 32 * ticks_per_frame, "Authoring probe: move failed.");
	require(m_Commands.Undo() && m_Tracks.at(m_Bone)[1].Time == 30 * ticks_per_frame, "Authoring probe: undo move failed.");
	require(m_Commands.Redo() && m_Tracks.at(m_Bone)[1].Time == 32 * ticks_per_frame, "Authoring probe: redo move failed.");
	DeleteKey(skeleton);
	require(m_Tracks.at(m_Bone).size() == 2, "Authoring probe: delete failed.");
	require(m_Commands.Undo() && m_Tracks.at(m_Bone).size() == 3, "Authoring probe: undo delete failed.");
	m_SelectedKey = -1;

	constexpr int FRAMES[]{ 0, 1, 15, 30, 31, 32, 45, 59, 60 };
	constexpr DirectX::XMFLOAT3 POINTS[]{ {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1} };
	const auto record = [&Actor, &skeleton, &require, &POINTS]()
	{
		std::vector<DirectX::XMFLOAT3> positions;
		for (const auto& bone : skeleton.Bones)
		{
			for (const auto& point : POINTS)
			{
				DirectX::XMFLOAT3 value{};
				require(Actor.TryGetBoneModelPoint(bone.Name, point, value), "Authoring probe: pose missing.");
				positions.push_back(value);
			}
		}
		return positions;
	};
	std::vector<std::vector<DirectX::XMFLOAT3>> draft;
	// Playerの白い剣の先端付近は右手ボーンのスキンウェイトで動く.
	constexpr DirectX::XMFLOAT3 RIGHT_BLADE_TIP{ 0.2600f, -0.0222f, -0.7987f };
	std::vector<DirectX::XMFLOAT3> draft_tips;
	for (const int frame : FRAMES)
	{
		ShowProbeFrame(Actor, frame);
		draft.push_back(record());
		DirectX::XMFLOAT3 tip{};
		require(Actor.TryGetBoneModelPoint(ARM[2], RIGHT_BLADE_TIP, tip), "Authoring probe: sword tip missing.");
		draft_tips.push_back(tip);
	}
	require(Export(Actor), "Authoring probe: export failed.");
	require(!Export(Actor), "Authoring probe: duplicate name was accepted.");
	const auto path{ Directory / "player__authoring_slash_trial.mclp" };
	require(Load(Actor, path), "Authoring probe: load failed.");
	std::ofstream report(Directory / "pose_compare.csv");
	report << "frame,bones,max_point_error_model_units,tolerance_model_units,blade_x,blade_y,blade_z,blade_error\n";
	constexpr float MAX_ERROR{ 0.0001f };
	for (std::size_t i{ 0 }; i < std::size(FRAMES); ++i)
	{
		ShowProbeFrame(Actor, FRAMES[i]);
		const auto loaded{ record() };
		float max_error{ 0.0f };
		for (std::size_t point{ 0 }; point < loaded.size(); ++point)
		{
			const auto delta{ DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&loaded[point]),
				DirectX::XMLoadFloat3(&draft[i][point])) };
			max_error = std::max(max_error, DirectX::XMVectorGetX(DirectX::XMVector3Length(delta)));
		}
		DirectX::XMFLOAT3 tip{};
		require(Actor.TryGetBoneModelPoint(ARM[2], RIGHT_BLADE_TIP, tip), "Authoring probe: loaded sword tip missing.");
		const auto tip_delta{ DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&tip), DirectX::XMLoadFloat3(&draft_tips[i])) };
		const float tip_error{ DirectX::XMVectorGetX(DirectX::XMVector3Length(tip_delta)) };
		report << FRAMES[i] << ',' << skeleton.Bones.size() << ',' << max_error << ',' << MAX_ERROR << ','
			<< tip.x << ',' << tip.y << ',' << tip.z << ',' << tip_error << std::endl;
		require(max_error <= MAX_ERROR && tip_error <= MAX_ERROR, "Authoring probe: loaded pose differs from draft.");
	}
	require(static_cast<bool>(report), "Authoring probe: report write failed.");
}

// 描画と同じ姿勢を指定コマで再評価する.
void PlayerClipAuthoring::ShowProbeFrame(MmdlActor& Actor, int Frame)
{
	Seek(static_cast<float>(Frame));
	ApplyPlayback(Actor);
	Actor.RefreshBonePose();
}

// ボーンを選択し、未確定の操作値を解除する.
void PlayerClipAuthoring::SelectBone(int Index) noexcept
{
	if (m_Bone == Index) { return; }
	m_Bone = Index;
	m_SelectedKey = -1;
	m_Adjustment = {};
}

// シークとコマ送りで再生を停止する.
void PlayerClipAuthoring::Seek(float Frame) noexcept
{
	const float end{ m_LoadedName.empty() ? static_cast<float>(LAST_FRAME) : m_LoadedLastFrame };
	m_Frame = std::clamp(Frame, 0.0f, end);
	m_Adjustment = {};
	m_IsPlaying = false;
}

// 同じボーンの同フレームにあるキーは更新する.
void PlayerClipAuthoring::InsertKey(const XSkeleton::SkeletalData& Skeleton)
{
	const auto frame{ static_cast<std::uint32_t>(std::lround(m_Frame)) };
	const auto ticks{ frame * (Skeleton.TicksPerSecond / CLIP_FPS) };
	m_Frame = static_cast<float>(frame);
	DirectX::XMFLOAT4 rotation{};
	DirectX::XMStoreFloat4(&rotation, SampleRotation(Skeleton, m_Bone));
	auto next{ m_Tracks };
	auto& keys{ next[m_Bone] };
	const auto where{ std::lower_bound(keys.begin(), keys.end(), ticks,
		[](const RotationKey& Key, std::uint32_t Time) { return Key.Time < Time; }) };
	if (where != keys.end() && where->Time == ticks) { where->Value = rotation; }
	else { keys.insert(where, { ticks, rotation }); }
	CommitKeys(std::move(next));
	Seek(static_cast<float>(frame));
	m_SelectedKey = m_MoveFrame = static_cast<int>(frame);
}

// 確定したキー移動を1操作として記録する.
void PlayerClipAuthoring::MoveKey(const XSkeleton::SkeletalData& Skeleton)
{
	if (m_SelectedKey < 0 || m_SelectedKey == m_MoveFrame) { return; }
	auto next{ m_Tracks };
	auto& keys{ next.at(m_Bone) };
	const auto ticks_per_frame{ Skeleton.TicksPerSecond / CLIP_FPS };
	const auto old_time{ static_cast<std::uint32_t>(m_SelectedKey) * ticks_per_frame };
	const auto new_time{ static_cast<std::uint32_t>(m_MoveFrame) * ticks_per_frame };
	const auto source{ std::find_if(keys.begin(), keys.end(), [old_time](const RotationKey& Key) { return Key.Time == old_time; }) };
	const auto destination{ std::find_if(keys.begin(), keys.end(), [new_time](const RotationKey& Key) { return Key.Time == new_time; }) };
	if (source == keys.end() || destination != keys.end())
	{
		m_MoveFrame = m_SelectedKey;
		return;
	}
	source->Time = new_time;
	std::sort(keys.begin(), keys.end(), [](const RotationKey& Left, const RotationKey& Right) { return Left.Time < Right.Time; });
	CommitKeys(std::move(next));
	m_SelectedKey = m_MoveFrame;
	Seek(static_cast<float>(m_SelectedKey));
}

// 選択したキーを削除する.
void PlayerClipAuthoring::DeleteKey(const XSkeleton::SkeletalData& Skeleton)
{
	auto next{ m_Tracks };
	auto& keys{ next.at(m_Bone) };
	const auto ticks{ static_cast<std::uint32_t>(m_SelectedKey) * (Skeleton.TicksPerSecond / CLIP_FPS) };
	std::erase_if(keys, [ticks](const RotationKey& Key) { return Key.Time == ticks; });
	if (keys.empty()) { next.erase(m_Bone); }
	CommitKeys(std::move(next));
	m_SelectedKey = -1;
	m_Adjustment = {};
}

// 確定前後のキーを共通コマンド履歴に保存する.
void PlayerClipAuthoring::CommitKeys(Tracks Next)
{
	m_Commands.Execute(std::make_unique<EditKeysCommand>(*this, m_Tracks, std::move(Next)));
}

// 選択ボーンのキーと再生位置を表示する.
void PlayerClipAuthoring::DrawTimeline(const XSkeleton::SkeletalData& Skeleton)
{
	const int end{ m_LoadedName.empty() ? LAST_FRAME : static_cast<int>(std::lround(m_LoadedLastFrame)) };
	if (ImGui::Button("<<")) { Seek(std::round(m_Frame) - 1.0f); }
	ImGui::SameLine();
	if (ImGui::Button(m_IsPlaying ? IMGUI_JP("停止") : IMGUI_JP("再生")))
	{
		if (m_Frame >= end) { Seek(0.0f); }
		m_IsPlaying = !m_IsPlaying;
		if (m_IsPlaying) { m_Adjustment = {}; }
	}
	ImGui::SameLine();
	if (ImGui::Button(">>")) { Seek(std::round(m_Frame) + 1.0f); }
	int frame{ static_cast<int>(std::lround(m_Frame)) };
	if (ImGui::SliderInt(IMGUI_JP("フレーム"), &frame, 0, end)) { Seek(static_cast<float>(frame)); }
	if (!m_LoadedName.empty()) { return; }

	if (ImGui::Button(IMGUI_JP("キー追加・更新"))) { InsertKey(Skeleton); }
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("戻す")) && m_Commands.Undo()) { m_SelectedKey = -1; m_Adjustment = {}; }
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("やり直す")) && m_Commands.Redo()) { m_SelectedKey = -1; m_Adjustment = {}; }

	const auto track{ m_Tracks.find(m_Bone) };
	const auto ticks_per_frame{ Skeleton.TicksPerSecond / CLIP_FPS };
	const auto position{ ImGui::GetCursorScreenPos() };
	const float width{ (std::max)(1.0f, ImGui::GetContentRegionAvail().x - 14.0f) };
	ImGui::InvisibleButton("KeyTrack", { width + 14.0f, 26.0f });
	auto* p_draw{ ImGui::GetWindowDrawList() };
	p_draw->AddLine({ position.x + 7.0f, position.y + 13.0f },
		{ position.x + width + 7.0f, position.y + 13.0f }, IM_COL32(90, 100, 116, 255));
	if (track != m_Tracks.end())
	{
		int hit_frame{ -1 };
		float hit_distance{ 7.0f };
		for (const auto& key : track->second)
		{
			const int key_frame{ static_cast<int>(key.Time / ticks_per_frame) };
			const float x{ position.x + 7.0f + width * static_cast<float>(key_frame) / LAST_FRAME };
			p_draw->AddRectFilled({ x - 3.0f, position.y + 6.0f }, { x + 3.0f, position.y + 20.0f },
				key_frame == m_SelectedKey ? IM_COL32(255, 200, 92, 255) : IM_COL32(100, 195, 230, 255));
			const float distance{ std::abs(x - ImGui::GetMousePos().x) };
			if (distance < hit_distance) { hit_frame = key_frame; hit_distance = distance; }
		}
		if (ImGui::IsItemClicked() && hit_frame >= 0)
		{
			m_SelectedKey = m_MoveFrame = hit_frame;
			Seek(static_cast<float>(hit_frame));
		}
	}
	const float playhead{ position.x + 7.0f + width * m_Frame / LAST_FRAME };
	p_draw->AddLine({ playhead, position.y + 2.0f }, { playhead, position.y + 24.0f }, IM_COL32_WHITE);
	if (m_SelectedKey >= 0)
	{
		ImGui::DragInt(IMGUI_JP("キー時刻"), &m_MoveFrame, 0.3f, 0, LAST_FRAME, "%d", ImGuiSliderFlags_AlwaysClamp);
		if (ImGui::IsItemDeactivatedAfterEdit()) { MoveKey(Skeleton); }
		if (ImGui::Button(IMGUI_JP("キー削除"))) { DeleteKey(Skeleton); }
	}
}

// 新規書き出しと作成済みクリップの選択.
void PlayerClipAuthoring::DrawFiles(MmdlActor& Actor)
{
	ImGui::Separator();
	if (m_LoadedName.empty())
	{
		ImGui::InputText(IMGUI_JP("クリップ名"), m_Name.data(), m_Name.size());
		if (ImGui::Button(IMGUI_JP("MCLPを書き出す"))) { Export(Actor); }
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("新規クリップ")) && !m_Tracks.empty())
		{
			CommitKeys({});
			Seek(0.0f);
			m_SelectedKey = -1;
			m_Status.clear();
		}
	}
	else
	{
		ImGui::TextUnformatted(m_LoadedName.c_str());
		if (ImGui::Button(IMGUI_JP("編集中のクリップへ戻る")))
		{
			m_LoadedName.clear();
			Actor.ClearEditorClip();
			Seek(0.0f);
		}
	}
	ImGui::TextUnformatted(IMGUI_JP("書き出したクリップ"));
	ImGui::SetNextItemWidth(-1.0f);
	if (ImGui::BeginCombo("##ExportedClips", IMGUI_JP("選んで再生")))
	{
		std::error_code error{};
		std::vector<std::filesystem::path> paths;
		for (std::filesystem::directory_iterator entry{ m_OutputDirectory, error }, end; !error && entry != end; entry.increment(error))
		{
			if (entry->is_regular_file(error) && entry->path().extension() == ".mclp" &&
				entry->path().filename().u8string().starts_with(u8"player__")) { paths.push_back(entry->path()); }
		}
		std::sort(paths.begin(), paths.end());
		for (const auto& path : paths)
		{
			// ImGuiの表示にはWindowsの既定コードページを経由せずUTF-8を渡す.
			const auto label{ path.stem().u8string() };
			if (ImGui::Selectable(reinterpret_cast<const char*>(label.c_str()))) { Load(Actor, path); }
		}
		ImGui::EndCombo();
	}
	ImGui::TextWrapped("%s", m_Status.c_str());
}

// 基準の位置・拡縮と編集した回転をMCLPへ書き出す.
bool PlayerClipAuthoring::Export(const MmdlActor& Actor)
{
	const std::string name{ m_Name.data() };
	if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos)
	{
		m_Status = IMGUI_JP("名前には英数字と _ を使ってください。");
		return false;
	}
	if (m_Tracks.empty()) { m_Status = IMGUI_JP("キーを追加してください。"); return false; }
	for (const auto& clip : Actor.GetClips())
	{
		if (_stricmp(clip.Name.c_str(), name.c_str()) == 0)
		{
			m_Status = IMGUI_JP("同名のクリップが存在します。");
			return false;
		}
	}

	RuntimeFormat::MclpData data{ name, static_cast<float>(LAST_FRAME) / CLIP_FPS, {} };
	const auto& skeleton{ Actor.GetEditorSkeleton() };
	for (const auto& [index, keys] : m_Tracks)
	{
		RuntimeFormat::MclpBoneTrack track{ static_cast<std::uint32_t>(index), {} };
		DirectX::XMVECTOR scale{}, rotation{}, position{};
		if (!DirectX::XMMatrixDecompose(&scale, &rotation, &position, DirectX::XMLoadFloat4x4(&skeleton.Bones[index].LocalBindMatrix)))
		{
			m_Status = IMGUI_JP("基準姿勢を分解できません。");
			return false;
		}
		for (const auto& key : keys)
		{
			const float ticks{ static_cast<float>(key.Time) };
			const float ticks_per_second{ static_cast<float>(skeleton.TicksPerSecond) };
			float seconds{ ticks / ticks_per_second };
			if (seconds * ticks_per_second < ticks) { seconds = std::nextafter(seconds, INFINITY); }
			RuntimeFormat::Keyframe frame{ seconds, {}, key.Value, {} };
			DirectX::XMStoreFloat3(&frame.Position, position);
			DirectX::XMStoreFloat3(&frame.Scale, scale);
			track.Keyframes.push_back(frame);
		}
		data.Tracks.push_back(std::move(track));
	}

	std::error_code error{};
	std::filesystem::create_directories(m_OutputDirectory, error);
	if (error) { m_Status = IMGUI_JP("保存フォルダを作成できません。"); return false; }
	const auto path{ m_OutputDirectory / (std::string{CLIP_PREFIX} + name + ".mclp") };
	wchar_t temporary[MAX_PATH]{};
	if (!GetTempFileNameW(m_OutputDirectory.c_str(), L"mcp", 0, temporary))
	{
		m_Status = IMGUI_JP("一時ファイルを作成できません。");
		return false;
	}
	const bool written{ RuntimeFormatIO::WriteMclp(temporary, data) };
	const bool moved{ written && MoveFileW(temporary, path.c_str()) != FALSE };
	if (!moved)
	{
		std::filesystem::remove(temporary, error);
		m_Status = IMGUI_JP("書き出せません。同名のファイルか保存先を確認してください。");
		return false;
	}
	const auto filename{ path.filename().u8string() };
	m_Status = reinterpret_cast<const char*>(filename.c_str());
	return true;
}

// 書き出したファイルを既存のアクター再生で読み戻す.
bool PlayerClipAuthoring::Load(MmdlActor& Actor, const std::filesystem::path& Path)
{
	if (!Actor.LoadEditorClip(Path))
	{
		m_Status = IMGUI_JP("クリップを読み込めません。");
		return false;
	}
	m_LoadedName = Actor.GetEditorClip().Name;
	m_LoadedLastFrame = static_cast<float>(Actor.GetEditorClip().MaxTime) * CLIP_FPS /
		static_cast<float>(Actor.GetEditorSkeleton().TicksPerSecond);
	Seek(0.0f);
	m_Status = IMGUI_JP("MCLPを読み込みました。");
	ApplyPlayback(Actor);
	return true;
}

// 編集と読み戻しの両方を同じ再生位置に合わせる.
void PlayerClipAuthoring::ApplyPlayback(MmdlActor& Actor)
{
	if (m_LoadedName.empty())
	{
		if (Actor.GetCurrentClipIndex() >= 0) { Actor.StopAnimation(); }
		Actor.SetPreviewPoseModifier(&PlayerClipAuthoring::ApplyDraft, this);
	}
	else
	{
		Actor.SetPreviewPoseModifier(nullptr, nullptr);
		Actor.SetEditorClipTime(m_Frame / CLIP_FPS);
	}
}

// 基準姿勢と既存の補間を使って選択時刻の回転を得る.
DirectX::XMVECTOR PlayerClipAuthoring::SampleRotation(const XSkeleton::SkeletalData& Skeleton, int Index) const noexcept
{
	DirectX::XMVECTOR scale{}, rotation{}, position{};
	if (!DirectX::XMMatrixDecompose(&scale, &rotation, &position,
		DirectX::XMLoadFloat4x4(&Skeleton.Bones[Index].LocalBindMatrix))) { return DirectX::XMQuaternionIdentity(); }
	const auto track{ m_Tracks.find(Index) };
	if (track != m_Tracks.end())
	{
		rotation = MmdlPlayback::InterpolateQuaternionKeys(track->second,
			m_Frame * static_cast<float>(Skeleton.TicksPerSecond / CLIP_FPS), rotation);
	}
	if (Index == m_Bone)
	{
		const auto adjusted{ DirectX::XMQuaternionRotationRollPitchYaw(DirectX::XMConvertToRadians(m_Adjustment.x),
			DirectX::XMConvertToRadians(m_Adjustment.y), DirectX::XMConvertToRadians(m_Adjustment.z)) };
		rotation = DirectX::XMQuaternionMultiply(adjusted, rotation);
	}
	return DirectX::XMQuaternionNormalize(rotation);
}

// GPU転送前に親相対姿勢と階層を作り直す.
void PlayerClipAuthoring::ApplyDraft(void* pContext, const XSkeleton::SkeletalData& Skeleton,
	std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Models)
{
	const auto& editor{ *static_cast<const PlayerClipAuthoring*>(pContext) };
	for (std::size_t i{ 0 }; i < Skeleton.Bones.size(); ++i)
	{
		const auto& bone{ Skeleton.Bones[i] };
		auto local{ DirectX::XMLoadFloat4x4(&bone.LocalBindMatrix) };
		const auto index{ static_cast<int>(i) };
		const auto& adjustment{ editor.m_Adjustment };
		const bool is_adjusted{ index == editor.m_Bone &&
			(adjustment.x != 0.0f || adjustment.y != 0.0f || adjustment.z != 0.0f) };
		if (is_adjusted || editor.m_Tracks.contains(index))
		{
			DirectX::XMVECTOR scale{}, rotation{}, position{};
			if (DirectX::XMMatrixDecompose(&scale, &rotation, &position, local))
			{
				local = DirectX::XMMatrixAffineTransformation(scale, DirectX::XMVectorZero(),
					editor.SampleRotation(Skeleton, index), position);
			}
		}
		Locals[i] = local;
		Models[i] = bone.ParentIndex >= 0 ? local * Models[bone.ParentIndex] : local;
	}
}
#endif
