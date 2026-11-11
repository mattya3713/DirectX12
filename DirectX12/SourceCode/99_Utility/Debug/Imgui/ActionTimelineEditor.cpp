#include "ActionTimelineEditor.h"

#include <algorithm>
#include <fstream>
#include <memory>
#include <type_traits>
#include <utility>

#include "ImGuiManager.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "99_Utility/FileManager/FileManager.h"

namespace {
	static_assert(std::is_nothrow_move_assignable_v<ActionTimelineEditor::SettingsData>);
	// ファイル名→アニメーションクリップ名の対応表(Player側StateのApplyNamedClip呼び出しと一致させる).
	struct ClipMapping
	{
		const char* FileName;
		const char* ClipName;
	};
	constexpr ClipMapping kClipMappings[] = {
		{ "AttackCombo_0.json", "player_attack1" },
		{ "AttackCombo_1.json", "player_attack2" },
		{ "AttackCombo_2.json", "player_attack3" },
		{ "Parry.json",         "player_parry"   },
	};

	constexpr float kTimelinePadRate = 1.05f; // 最長時刻に対する表示余白の割合.

	/**********************************************************
	* @brief     : 編集データを比較する.
	* @param[in] : A 比較するデータ.
	* @param[in] : B 比較するデータ.
	* @return    : bool 同じ内容ならtrue.
	**********************************************************/
	bool SettingsEquals(const ActionTimelineEditor::SettingsData& A, const ActionTimelineEditor::SettingsData& B)
	{
		return A.ComboStartTime == B.ComboStartTime &&
		       A.MinComboTransTime == B.MinComboTransTime &&
		       A.ComboEndTime == B.ComboEndTime &&
		       A.Windows == B.Windows;
	}

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : タイムライン編集の取り消しと再実行.
	* @pattern   : Command.
	**********************************************************************************/
	class TimelineStateCommand final : public IEditorCommand
	{
	public:
		/**********************************************************
		* @brief     : 編集履歴を初期化する.
		* @param[in] : pOwner   編集対象.
		* @param[in] : OldState 編集前の値.
		* @param[in] : NewState 編集後の値.
		* @param[in] : pLabel   履歴より長く保持される操作名.
		**********************************************************/
		TimelineStateCommand(ActionTimelineEditor* pOwner, ActionTimelineEditor::SettingsData OldState,
			ActionTimelineEditor::SettingsData NewState, const char* pLabel)
			: m_pOwner   { pOwner }
			, m_OldState { std::move(OldState) }
			, m_NewState { std::move(NewState) }
			, m_Label    { pLabel }
		{
		}

		TimelineStateCommand(const TimelineStateCommand&) = delete;
		TimelineStateCommand& operator=(const TimelineStateCommand&) = delete;

		void Execute() override { m_pOwner->ApplySettings(m_NewState); }
		void Undo() override { m_pOwner->ApplySettings(m_OldState); }
		const char* GetLabel() const override { return m_Label; }

	private:
		ActionTimelineEditor* const m_pOwner; // 編集対象.
		const ActionTimelineEditor::SettingsData m_OldState; // 編集前.
		const ActionTimelineEditor::SettingsData m_NewState; // 編集後.
		const char* const m_Label; // 操作名.
	};
}

// 初期化.
ActionTimelineEditor::ActionTimelineEditor()
	: m_FileNames        {}
	, m_SelectedFile     {}
	, m_SelectedPath     {}
	, m_Data             {}
	, m_ClipName         {}
	, m_SelectedWindow   { -1 }
	, m_ScrubSeconds     { 0.0f }
	, m_DragMode         { DragMode::None }
	, m_DragWindow       { -1 }
	, m_DragGrabOffset   { 0.0f }
	, m_DragStartSnapshot{}
	, m_IsSaveFailed     { false }
	, m_IsLoadFailed     { false }
	, m_Commands         {}
{
	m_IsLoadFailed = !ScanFiles();

	// 初回は先頭のファイルを選択して読み込んでおく(アクターは未確定なのでクリップ再生はしない).
	if (!m_FileNames.empty())
	{
		m_SelectedFile = m_FileNames.front();
		if (!LoadSelected(nullptr)) { m_IsLoadFailed = true; m_SelectedFile.clear(); }
	}
}

// 編集画面を描画する.
void ActionTimelineEditor::Draw(MmdlActor& Actor)
{
	ImGui::SetNextWindowPos(ImVec2(500.0f, 430.0f), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin(IMGUI_JP("Action Timeline Editor"))) { ImGui::End(); return; }

	// 編集中のドラッグが履歴へ積まれるまでは取り消し・やり直しを受け付けない.
	if (m_DragMode == DragMode::None || m_DragMode == DragMode::Scrub)
	{
		m_Commands.HandleShortcuts();
	}

	// 数値直接入力等で範囲外になった値はドラッグ編集と同じ制約へ常時クランプする.
	if (ClampSettings(m_Data)) {
		ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.2f, 1.0f),
			IMGUI_JP("範囲外の入力を補正しました(詳細はタイムライン/一覧を参照)"));
	}

	if (!m_SelectedPath.empty() && ImGui::Button(IMGUI_JP("保存")))
	{
		m_IsSaveFailed = !SaveSelected();
	}
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("再読込")))
	{
		m_IsLoadFailed = !ScanFiles();
		if (!m_IsLoadFailed) { m_IsLoadFailed = !LoadSelected(&Actor); }
		if (!m_IsLoadFailed) { m_IsSaveFailed = false; }
	}

	// 対象JSONの選択(コンボ). 選択が変わったら読み直す.
	const std::string previous = m_SelectedFile;
	ImGuiManager::Combo("アクション", m_SelectedFile, m_FileNames);
	if (!m_FileNames.empty() && m_SelectedFile != previous)
	{
		m_IsLoadFailed = !LoadSelected(&Actor);
		if (m_IsLoadFailed) { m_SelectedFile = previous; }
		else { m_IsSaveFailed = false; }
	}

	if (m_IsSaveFailed) { ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), IMGUI_JP("保存に失敗しました.")); }
	if (m_IsLoadFailed) { ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), IMGUI_JP("読み込みに失敗しました.")); }

	ImGui::Separator();

	// コンボタイミングの数値編集(タイムライン上でも調整可能).
	// NOTE: ラッパー(Tweak等)には素の日本語リテラルを渡す(内部でUTF-8へ自動変換される).
	ImGuiManager::Tweak("コンボ受付開始", m_Data.ComboStartTime, 0.0f, 10.0f);
	ImGuiManager::Tweak("最低遷移時刻", m_Data.MinComboTransTime, 0.0f, 10.0f);
	ImGuiManager::Tweak("終了時刻", m_Data.ComboEndTime, 0.1f, 10.0f);

	ImGui::Separator();

	DrawTimeline(Actor);

	ImGui::Separator();

	// ColliderWindowsの一覧編集(タイムラインと同じメンバを操作する).
	if (ImGui::Button(IMGUI_JP("判定区間を追加")))
	{
		m_Data.Windows.push_back({ m_ScrubSeconds, 0.1f });
		m_SelectedWindow = static_cast<int>(m_Data.Windows.size()) - 1;
	}

	for (size_t i = 0; i < m_Data.Windows.size(); ++i)
	{
		WindowParam& window = m_Data.Windows[static_cast<size_t>(i)];
		ImGui::PushID(static_cast<int>(i));

		char label[32] = {};
		sprintf_s(label, "Window %d##select", static_cast<int>(i));
		if (ImGui::SmallButton(label))
		{
			m_SelectedWindow = (m_SelectedWindow == static_cast<int>(i)) ? -1 : static_cast<int>(i);
		}
		ImGui::SameLine();

		ImGuiManager::Tweak("開始", window.Start, 0.0f, m_Data.ComboEndTime);
		ImGuiManager::Tweak("長さ", window.Duration, 0.01f, m_Data.ComboEndTime);

		if (ImGui::SmallButton(IMGUI_JP("削除")))
		{
			m_Data.Windows.erase(m_Data.Windows.begin() + static_cast<ptrdiff_t>(i));
			m_SelectedWindow = -1;
			ImGui::PopID();
			break;
		}

		ImGui::PopID();
	}

	ImGui::End();
}

// 編集データを差し替える.
void ActionTimelineEditor::ApplySettings(const SettingsData& Data)
{
	// 自身への反映は不要.
	if (&Data == &m_Data) { return; }

	// 反映前にコピーを用意する.
	SettingsData copied{ Data };
	m_Data = std::move(copied);
}

// アクションのファイル一覧を更新する.
bool ActionTimelineEditor::ScanFiles()
{
	std::vector<std::string> files{};
	std::error_code error{};
	std::filesystem::directory_iterator it{ kJsonDir, error };
	if (error) { return false; }

	const std::filesystem::directory_iterator end{};
	for (; it != end; it.increment(error))
	{
		if (error) { return false; }
		const bool is_file = it->is_regular_file(error);
		if (error) { return false; }
		if (is_file && it->path().extension() == ".json") {
			files.push_back(it->path().filename().string());
		}
	}
	if (error) { return false; }

	std::sort(files.begin(), files.end());
	m_FileNames = std::move(files);
	return true;
}

// 選択中のファイルを読み込む.
bool ActionTimelineEditor::LoadSelected(MmdlActor* pActor)
{
	if (m_SelectedFile.empty()) { return false; }
	const std::filesystem::path path = std::filesystem::path(kJsonDir) / m_SelectedFile;
	std::ifstream file(path);
	if (!file) { return false; }
	const nlohmann::json data = nlohmann::json::parse(file, nullptr, false);
	if (!data.is_object()) { return false; }

	SettingsData loaded{};
	try {
		loaded.ComboStartTime    = data.value("ComboStartTime", 0.0f);
		loaded.MinComboTransTime = data.value("MinComboTransTime", 0.0f);
		loaded.ComboEndTime      = data.value("ComboEndTime", 1.0f);
		if (data.contains("ColliderWindows")) {
			if (!data["ColliderWindows"].is_array()) { return false; }
			for (const nlohmann::json& window : data["ColliderWindows"]) {
				if (!window.is_object()) { return false; }
				loaded.Windows.push_back({ window.value("start", 0.0f), window.value("duration", 0.1f) });
			}
		}
	}
	catch (const nlohmann::json::exception&) { return false; }

	// 正しく読み込めた場合だけ編集中の設定を切り替える.
	m_SelectedPath   = path;
	m_Data           = std::move(loaded);
	m_SelectedWindow = -1;
	m_ScrubSeconds   = 0.0f;
	m_DragMode       = DragMode::None;
	m_DragWindow     = -1;
	m_ClipName       = FindClipName();
	m_Commands.Clear();

	// アクション切り替えに合わせて該当クリップを先頭から再生し直す
	// (SetCurrentFrameによる外部駆動状態からの復帰も兼ねる).
	if (pActor && !m_ClipName.empty())
	{
		pActor->PlayAnimation(m_ClipName);
	}
	return true;
}

// 選択中のファイルを保存する.
bool ActionTimelineEditor::SaveSelected()
{
	// 保存用の値を補正する.
	SettingsData saved = m_Data;
	ClampSettings(saved);

	// タイムラインで編集しない再生設定も残す.
	nlohmann::json out;
	{
		std::ifstream file(m_SelectedPath);
		if (!file) { return false; }
		out = nlohmann::json::parse(file, nullptr, false);
	}
	if (!out.is_object()) { return false; }

	nlohmann::json windows = nlohmann::json::array();
	for (const WindowParam& window : saved.Windows)
	{
		windows.push_back({ { "start", window.Start }, { "duration", window.Duration } });
	}

	out["ComboStartTime"]    = saved.ComboStartTime;
	out["MinComboTransTime"] = saved.MinComboTransTime;
	out["ComboEndTime"]      = saved.ComboEndTime;
	out["ColliderWindows"]   = windows;

	if (!FileManager::JsonSave(m_SelectedPath, out)) { return false; }
	m_Data = std::move(saved);
	return true;
}

// 対応するクリップ名を取得する.
const char* ActionTimelineEditor::FindClipName() const
{
	for (const ClipMapping& mapping : kClipMappings)
	{
		if (m_SelectedFile == mapping.FileName) { return mapping.ClipName; }
	}
	return "";
}

// 再生位置を反映する.
void ActionTimelineEditor::ApplyScrub(MmdlActor& Actor)
{
	if (!m_ClipName.empty() && Actor.GetCurrentClipIndex() < 0)
	{
		// 未再生状態ではSetCurrentFrameが無視されるため、まずクリップを起動する.
		Actor.PlayAnimation(m_ClipName);
	}
	Actor.SetCurrentFrame(m_ScrubSeconds * 30.0f);
}

// タイムラインを描画する.
void ActionTimelineEditor::DrawTimeline(MmdlActor& Actor)
{
	const float time_max = TimeMax();
	const float width    = ImGui::GetContentRegionAvail().x;
	const ImVec2 origin  = ImGui::GetCursorScreenPos();
	ImDrawList* draw     = ImGui::GetWindowDrawList();

	const auto time_to_x = [&](float time) { return origin.x + (time / time_max) * width; };
	const auto x_to_time = [&](float x)     { return ((x - origin.x) / width) * time_max; };

	ImGui::InvisibleButton("##timeline", ImVec2(width, kBarHeight));
	const bool is_hovered = ImGui::IsItemHovered();
	ImGuiIO& io = ImGui::GetIO();

	// バー背景.
	draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + kBarHeight), IM_COL32(38, 38, 38, 255), 3.0f);

	// 0.1秒刻みのグリッドと秒ラベル.
	for (float tick = 0.0f; tick <= time_max; tick += 0.1f)
	{
		const float x = time_to_x(tick);
		draw->AddLine(ImVec2(x, origin.y + kBarHeight - 6.0f), ImVec2(x, origin.y + kBarHeight), IM_COL32(90, 90, 90, 255));
		if (static_cast<int>(tick * 10.0f + 0.5f) % 5 == 0)
		{
			char text[16] = {};
			snprintf(text, sizeof(text), "%.1fs", tick);
			draw->AddText(ImVec2(x + 2.0f, origin.y + kBarHeight - 14.0f), IM_COL32(150, 150, 150, 255), text);
		}
	}

	// ComboStartTime/MinComboTransTimeのマーカー(上から下への縦線).
	const auto draw_marker = [&](float time, ImU32 color) {
		const float x = time_to_x(time);
		draw->AddLine(ImVec2(x, origin.y), ImVec2(x, origin.y + kBarHeight), color, 2.0f);
	};
	draw_marker(m_Data.ComboStartTime,    IM_COL32(235, 210, 70, 255));
	draw_marker(m_Data.MinComboTransTime, IM_COL32(80, 200, 240, 255));

	// 攻撃判定区間(半透明の緑. 選択中は明るい縁取り).
	for (size_t i = 0; i < m_Data.Windows.size(); ++i)
	{
		const WindowParam& window = m_Data.Windows[i];
		const float x0 = time_to_x(window.Start);
		const float x1 = time_to_x(window.Start + window.Duration);
		const bool is_selected = (static_cast<int>(i) == m_SelectedWindow);

		draw->AddRectFilled(ImVec2(x0, origin.y), ImVec2(x1, origin.y + kBarHeight),
			is_selected ? IM_COL32(110, 230, 140, 130) : IM_COL32(80, 190, 120, 80));
		draw->AddRect(ImVec2(x0, origin.y), ImVec2(x1, origin.y + kBarHeight),
			is_selected ? IM_COL32(240, 240, 160, 255) : IM_COL32(80, 190, 120, 255));

		// 右端ハンドル(Duration変更のつまみ).
		draw->AddRectFilled(ImVec2(x1 - 3.0f, origin.y), ImVec2(x1 + 3.0f, origin.y + kBarHeight), IM_COL32(220, 220, 220, 200));
	}

	// 再生位置カーソル(MmdlActorの実際の再生位置に追従する).
	{
		const float current = Actor.GetCurrentAnimationSeconds();
		const float x = time_to_x(current);
		draw->AddLine(ImVec2(x, origin.y), ImVec2(x, origin.y + kBarHeight), IM_COL32(255, 110, 70, 255), 2.0f);
	}
	draw->AddRect(ImVec2(origin.x, origin.y), ImVec2(origin.x + width, origin.y + kBarHeight), IM_COL32(120, 120, 120, 255));

	{
		char scrub_text[32] = {};
		snprintf(scrub_text, sizeof(scrub_text), "scrub: %.2fs", m_ScrubSeconds);
		ImGuiManager::Text(scrub_text);
	}

	// 区間を先頭から調べ、右端または区間内を選択する. 該当しなければマーカー、スクラブの順で選択する.
	if (is_hovered && ImGui::IsMouseClicked(0))
	{
		const float t = x_to_time(io.MousePos.x);
		m_DragMode   = DragMode::Scrub;
		m_DragWindow = -1;

		for (size_t i = 0; i < m_Data.Windows.size(); ++i)
		{
			const WindowParam& window = m_Data.Windows[i];
			if (std::abs(io.MousePos.x - time_to_x(window.Start + window.Duration)) <= kHandleGrabPx)
			{
				m_DragMode   = DragMode::ResizeWindow;
				m_DragWindow = static_cast<int>(i);
				m_SelectedWindow = static_cast<int>(i);
				break;
			}
			if (io.MousePos.x >= time_to_x(window.Start) && io.MousePos.x <= time_to_x(window.Start + window.Duration))
			{
				m_DragMode       = DragMode::MoveWindow;
				m_DragWindow     = static_cast<int>(i);
				m_DragGrabOffset = t - window.Start;
				m_SelectedWindow = static_cast<int>(i);
				break;
			}
		}

		if (m_DragMode == DragMode::Scrub)
		{
			if (std::abs(io.MousePos.x - time_to_x(m_Data.ComboStartTime)) <= kHandleGrabPx)
			{
				m_DragMode = DragMode::MoveComboStart;
			}
			else if (std::abs(io.MousePos.x - time_to_x(m_Data.MinComboTransTime)) <= kHandleGrabPx)
			{
				m_DragMode = DragMode::MoveMinTrans;
			}
		}

		// 編集を伴うドラッグなら開始時の状態を記録しておく(確定時にUndoコマンドへ積む).
		if (m_DragMode != DragMode::Scrub && m_DragMode != DragMode::None)
		{
			try
			{
				m_DragStartSnapshot = m_Data;
			}
			catch (...)
			{
				m_DragMode = DragMode::None;
				throw;
			}
		}
	}

	// ドラッグ中の反映(毎フレーム現在のマウスXへ追従させる).
	if (ImGui::IsMouseDown(0) && m_DragMode != DragMode::None && is_hovered)
	{
		const float t = std::clamp(x_to_time(io.MousePos.x), 0.0f, time_max);

		switch (m_DragMode)
		{
		case DragMode::Scrub:
			m_ScrubSeconds = t;
			ApplyScrub(Actor);
			break;
		case DragMode::ResizeWindow:
			if (m_DragWindow >= 0 && m_DragWindow < static_cast<int>(m_Data.Windows.size()))
			{
				WindowParam& window = m_Data.Windows[static_cast<size_t>(m_DragWindow)];
				window.Duration = std::clamp(t - window.Start, 0.01f, time_max);
			}
			break;
		case DragMode::MoveWindow:
			if (m_DragWindow >= 0 && m_DragWindow < static_cast<int>(m_Data.Windows.size()))
			{
				WindowParam& window = m_Data.Windows[static_cast<size_t>(m_DragWindow)];
				const float duration = window.Duration;
				window.Start = std::clamp(t - m_DragGrabOffset, 0.0f, time_max - duration);
			}
			break;
		case DragMode::MoveComboStart:
			m_Data.ComboStartTime = std::min(t, m_Data.ComboEndTime);
			break;
		case DragMode::MoveMinTrans:
			m_Data.MinComboTransTime = std::min(t, m_Data.ComboEndTime);
			break;
		default:
			break;
		}
	}
	else
	{
		// ドラッグ確定(ドラッグ中でなければ即座に抜ける).
		CommitDrag();
	}
}

// ドラッグ確定: 開始時と値が変わっていればUndo履歴へ積む(スクラブは履歴対象外).
void ActionTimelineEditor::CommitDrag()
{
	// 変更なし・スクラブ・ドラッグ中でなければ履歴に積まずに終える.
	if (m_DragMode == DragMode::None || m_DragMode == DragMode::Scrub ||
	    SettingsEquals(m_DragStartSnapshot, m_Data))
	{
		m_DragMode = DragMode::None;
		return;
	}

	const char* p_label = "edit";
	switch (m_DragMode)
	{
	case DragMode::MoveWindow:    p_label = "区間移動"; break;
	case DragMode::ResizeWindow:  p_label = "区間長変更"; break;
	case DragMode::MoveComboStart: p_label = "コンボ受付開始移動"; break;
	case DragMode::MoveMinTrans:   p_label = "最低遷移時刻移動"; break;
	default: break;
	}

	try
	{
		auto p_command = std::make_unique<TimelineStateCommand>(this, m_DragStartSnapshot, m_Data, p_label);
		m_Commands.Execute(std::move(p_command));
	}
	catch (...)
	{
		// 履歴へ積めなければ編集前の状態へ戻す(SettingsDataのムーブ代入はnothrow保証あり).
		m_Data = std::move(m_DragStartSnapshot);
		m_DragMode = DragMode::None;
		throw;
	}

	m_DragMode = DragMode::None;
}

// 表示範囲を取得する.
float ActionTimelineEditor::TimeMax() const
{
	float latest = m_Data.ComboEndTime;
	for (const WindowParam& window : m_Data.Windows)
	{
		latest = std::max(latest, window.Start + window.Duration);
	}
	return std::max(latest * kTimelinePadRate, 0.1f);
}
