#include "stdafx.h"
#include "CutSceneEditor.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <utility>

#include "ImGuiManager.h"
#include "00_Game/80_CutScene/CutScenePlayer.h"
#include "99_Utility/FileManager/FileManager.h"
#include "99_Utility/Math/Easing/Easing.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	constexpr const char* JSON_DIR{ "Data/Json/CutScene" };
	// MyEasing::Typeの順にイージングの表示名を並べる.
	const char* const EASING_LABELS[] = {
		IMGUI_JP("等速"),
		IMGUI_JP("正弦（入り）"), IMGUI_JP("正弦（出）"), IMGUI_JP("正弦（入り・出）"),
		IMGUI_JP("二次（入り）"), IMGUI_JP("二次（出）"), IMGUI_JP("二次（入り・出）"),
		IMGUI_JP("三次（入り）"), IMGUI_JP("三次（出）"), IMGUI_JP("三次（入り・出）"),
		IMGUI_JP("四次（入り）"), IMGUI_JP("四次（出）"), IMGUI_JP("四次（入り・出）"),
		IMGUI_JP("五次（入り）"), IMGUI_JP("五次（出）"), IMGUI_JP("五次（入り・出）"),
		IMGUI_JP("指数（入り）"), IMGUI_JP("指数（出）"), IMGUI_JP("指数（入り・出）"),
		IMGUI_JP("円弧（入り）"), IMGUI_JP("円弧（出）"), IMGUI_JP("円弧（入り・出）"),
		IMGUI_JP("行き過ぎ（入り）"), IMGUI_JP("行き過ぎ（出）"), IMGUI_JP("行き過ぎ（入り・出）"),
		IMGUI_JP("弾性（入り）"), IMGUI_JP("弾性（出）"), IMGUI_JP("弾性（入り・出）"),
		IMGUI_JP("跳ね返り（入り）"), IMGUI_JP("跳ね返り（出）"), IMGUI_JP("跳ね返り（入り・出）"),
	};
	static_assert(std::size(EASING_LABELS) == static_cast<size_t>(MyEasing::Type::InOutBounce) + 1);

	const char* TrackTypeName(eCutSceneTrackType Type) noexcept
	{
		switch (Type) {
		case eCutSceneTrackType::Camera:   return "Camera";
		case eCutSceneTrackType::SkinMesh: return "SkinMesh";
		case eCutSceneTrackType::Sound:    return "Sound";
		default: return "?";
		}
	}

	// 保存するトラック名とは別に、種別の表示名を返す.
	const char* TrackTypeLabel(eCutSceneTrackType Type) noexcept
	{
		switch (Type) {
		case eCutSceneTrackType::Camera:   return IMGUI_JP("カメラ");
		case eCutSceneTrackType::SkinMesh: return IMGUI_JP("モデル");
		case eCutSceneTrackType::Sound:    return IMGUI_JP("音声");
		default: return IMGUI_JP("不明");
		}
	}

	// エディターで追加するキーフレームの初期値を作る.
	CutSceneKeyframe MakeEditorKeyframe(float Time)
	{
		CutSceneKeyframe frame{};
		frame.Time     = Time;
		frame.Scale    = 1.0f;
		frame.Position = { 0.0f, 1.0f, 0.0f };
		return frame;
	}
}

// 初期化.
CutSceneEditor::CutSceneEditor()
	: m_Event         {}
	, m_SelectedTrack { -1 }
	, m_SelectedFrame { -1 }
	, m_LoadName      {}
	, m_pFileError    { nullptr }
	, m_bOpen         { false }
{
}

// カットシーン編集画面を描画.
void CutSceneEditor::Draw()
{
	if (!m_bOpen) { return; }
	if (!ImGui::Begin(IMGUI_JP("カットシーンエディター###Cut Scene Editor"), &m_bOpen)) {
		ImGui::End();
		return;
	}

	// イベント名.
	char name_buffer[128]{};
	m_Event.Name.copy(name_buffer, sizeof(name_buffer) - 1);
	if (ImGui::InputText(IMGUI_JP("イベント名"), name_buffer, sizeof(name_buffer))) {
		m_Event.Name = name_buffer;
	}

	ImGui::Text(IMGUI_JP("再生時間: %.2f秒"), m_Event.TotalDuration);

	// トラック一覧.
	ImGui::Separator();
	if (ImGui::BeginListBox("##Tracks", ImVec2(-1.0f, 100.0f))) {
		for (size_t i{ 0 }; i < m_Event.Tracks.size(); ++i) {
			const CutSceneTrack& track = m_Event.Tracks[i];
			const bool is_selected = (static_cast<int>(i) == m_SelectedTrack);
			if (ImGui::Selectable((std::string(TrackTypeLabel(track.Type)) + ": " + track.Name).c_str(), is_selected)) {
				m_SelectedTrack = static_cast<int>(i);
				m_SelectedFrame = -1;
			}
		}
		ImGui::EndListBox();
	}

	// トラック追加.
	static int new_track_type{ 0 };
	ImGui::SetNextItemWidth(120.0f);
	ImGui::Combo("##NewTrackType", &new_track_type, IMGUI_JP("カメラ\0モデル\0音声\0"));
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("トラック追加"))) {
		CutSceneTrack track{};
		track.Type = static_cast<eCutSceneTrackType>(new_track_type);
		track.Name = TrackTypeName(track.Type);
		track.Keyframes.push_back(MakeEditorKeyframe(0.0f));

		m_Event.Tracks.push_back(std::move(track));
		m_SelectedTrack = static_cast<int>(m_Event.Tracks.size()) - 1;
		m_SelectedFrame = -1;
	}
	ImGui::SameLine();
	if (m_SelectedTrack >= 0 && ImGui::Button(IMGUI_JP("トラック削除"))) {
		m_Event.Tracks.erase(m_Event.Tracks.begin() + m_SelectedTrack);
		m_SelectedTrack = -1;
		m_SelectedFrame = -1;
	}

	// 選択トラックのプロパティとキーフレーム.
	if (m_SelectedTrack >= 0 && m_SelectedTrack < static_cast<int>(m_Event.Tracks.size())) {
		DrawTrackProperties();
		DrawKeyframeList();
	}

	// 編集した時刻を保存とプレビューに反映する.
	m_Event.RecalculateDuration();

	// 保存/読込/プレビュー.
	ImGui::Separator();
	if (ImGui::Button(IMGUI_JP("保存"))) {
		m_pFileError = SaveToFile() ? nullptr : IMGUI_JP("保存に失敗しました");
	}
	ImGui::SameLine();

	char load_buffer[128]{};
	m_LoadName.copy(load_buffer, sizeof(load_buffer) - 1);
	ImGui::SetNextItemWidth(150.0f);
	if (ImGui::InputText(IMGUI_JP("読込名"), load_buffer, sizeof(load_buffer))) {
		m_LoadName = load_buffer;
	}
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("読込")) && !m_LoadName.empty()) {
		m_pFileError = LoadFromFile(m_LoadName) ? nullptr : IMGUI_JP("読み込みに失敗しました");
	}
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("プレビュー再生")) && !m_Event.Tracks.empty()) {
		if (CutScenePlayer* p_player = ServiceLocator::Get<CutScenePlayer>()) {
			p_player->PlayEvent(m_Event, nullptr);
		}
	}
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("停止"))) {
		if (CutScenePlayer* p_player = ServiceLocator::Get<CutScenePlayer>()) {
			p_player->Stop();
		}
	}

	// ファイル操作の失敗を表示する.
	if (m_pFileError) { ImGui::TextUnformatted(m_pFileError); }

	ImGui::End();
}

// トラックの設定を描画.
void CutSceneEditor::DrawTrackProperties()
{
	CutSceneTrack& track = m_Event.Tracks[m_SelectedTrack];

	ImGui::Separator();
	ImGui::Text(IMGUI_JP("種別: %s"), TrackTypeLabel(track.Type));

	int target_mode = static_cast<int>(track.TargetMode);
	if (ImGui::Combo(IMGUI_JP("ターゲット"), &target_mode, IMGUI_JP("新規に生成\0既存の対象\0"))) {
		track.TargetMode = static_cast<eCutSceneTargetMode>(target_mode);
	}

	if (track.Type == eCutSceneTrackType::SkinMesh || track.Type == eCutSceneTrackType::Camera) {
		char key_buffer[64]{};
		track.TargetKey.copy(key_buffer, sizeof(key_buffer) - 1);
		if (ImGui::InputText(IMGUI_JP("対象キー（Player / Boss）"), key_buffer, sizeof(key_buffer))) {
			track.TargetKey = key_buffer;
		}
	}

	if (track.Type == eCutSceneTrackType::SkinMesh) {
		char clip_buffer[64]{};
		track.AnimClipName.copy(clip_buffer, sizeof(clip_buffer) - 1);
		if (ImGui::InputText(IMGUI_JP("アニメクリップ"), clip_buffer, sizeof(clip_buffer))) {
			track.AnimClipName = clip_buffer;
		}
	}

	if (track.Type == eCutSceneTrackType::Sound) {
		char sound_buffer[64]{};
		track.SoundName.copy(sound_buffer, sizeof(sound_buffer) - 1);
		if (ImGui::InputText(IMGUI_JP("SE名"), sound_buffer, sizeof(sound_buffer))) {
			track.SoundName = sound_buffer;
		}
		ImGui::Checkbox(IMGUI_JP("ループ"), &track.IsLoopSound);
	}
}

// キーフレームを編集.
void CutSceneEditor::DrawKeyframeList()
{
	CutSceneTrack& track = m_Event.Tracks[m_SelectedTrack];

	ImGui::Separator();
	if (ImGui::Button(IMGUI_JP("キーフレーム追加"))) {
		track.Keyframes.push_back(MakeEditorKeyframe(track.EndTime() + 1.0f));
		m_SelectedFrame = static_cast<int>(track.Keyframes.size()) - 1;
	}
	ImGui::SameLine();
	if (m_SelectedFrame >= 0 && ImGui::Button(IMGUI_JP("キーフレーム削除"))) {
		track.Keyframes.erase(track.Keyframes.begin() + m_SelectedFrame);
		m_SelectedFrame = -1;
	}

	for (size_t i{ 0 }; i < track.Keyframes.size(); ++i) {
		CutSceneKeyframe& frame = track.Keyframes[i];

		char header[64]{};
		std::snprintf(header, sizeof(header), IMGUI_JP("キーフレーム %d（%.2f秒）"), static_cast<int>(i), frame.Time);

		const bool is_open = ImGui::TreeNode((void*)(intptr_t)i, "%s%s",
			header,
			(static_cast<int>(i) == m_SelectedFrame) ? IMGUI_JP(" [選択中]") : "");
		if (ImGui::IsItemClicked()) {
			m_SelectedFrame = static_cast<int>(i);
		}
		if (!is_open) { continue; }

		ImGui::DragFloat(IMGUI_JP("時刻"), &frame.Time, 0.01f, 0.0f, 60.0f, "%.2fs");
		ImGui::DragFloat3(IMGUI_JP("位置"), &frame.Position.x, 0.05f);
		ImGui::DragFloat3(IMGUI_JP("回転(度)"), &frame.RotationDeg.x, 0.5f);
		ImGui::DragFloat(IMGUI_JP("スケール"), &frame.Scale, 0.01f, 0.05f, 10.0f, "%.2f");

		if (track.Type == eCutSceneTrackType::Camera) {
			ImGui::DragFloat3(IMGUI_JP("注視点"), &frame.LookAt.x, 0.05f);
		}

		int easing = static_cast<int>(frame.Easing);
		const int last_easing = static_cast<int>(std::size(EASING_LABELS)) - 1;
		const char* p_easing_label = EASING_LABELS[std::clamp(easing, 0, last_easing)];
		if (ImGui::SliderInt(IMGUI_JP("イージング"), &easing, 0, last_easing, p_easing_label)) {
			frame.Easing = static_cast<MyEasing::Type>(easing);
		}

		ImGui::TreePop();
	}
}

// カットシーンを保存.
bool CutSceneEditor::SaveToFile() const
{
	if (m_Event.Name.empty()) { return false; }

	std::error_code error{};
	std::filesystem::create_directories(JSON_DIR, error);
	if (error) { return false; }

	const std::filesystem::path path = std::filesystem::path{ JSON_DIR } / (m_Event.Name + ".json");
	return FileManager::JsonSave(path, CutSceneEventToJson(m_Event));
}

// カットシーンを読み込む.
bool CutSceneEditor::LoadFromFile(const std::string& Name)
{
	std::ifstream file{ std::filesystem::path{ JSON_DIR } / (Name + ".json") };
	if (!file) { return false; }

	// 構文エラーは編集画面で扱い、読込に失敗した場合は編集内容を保持する.
	const nlohmann::json data = nlohmann::json::parse(file, nullptr, false);
	CutSceneEvent event{};
	if (!data.is_object() || !CutSceneEventFromJson(data, event)) { return false; }

	if (event.Name.empty()) { event.Name = Name; }
	event.RecalculateDuration();
	m_Event         = std::move(event);
	m_SelectedTrack = -1;
	m_SelectedFrame = -1;

	return true;
}
