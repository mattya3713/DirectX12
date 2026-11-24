#include "ActionTimelineEditor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <type_traits>
#include <utility>

#include "ImGuiManager.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#if _DEBUG
#include "10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h"
#endif
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "10_Ggraphic/20_Render/Sprite/SpriteRenderer.h"
#include "10_Ggraphic/20_Render/Sprite/TextRenderer.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/00_Scene/SceneManager.h"
#include "00_Game/50_Input/Input.h"
#include "99_Utility/FileManager/FileManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	static_assert(std::is_nothrow_move_assignable_v<ActionTimelineEditor::SettingsData>);
	// ファイル名→アニメーションクリップ名の対応表(Player側StateのApplyNamedClip呼び出しと一致させる).
	struct ClipMapping
	{
		const char* FileName;
		const char* ClipName;
	};
	constexpr ClipMapping CLIP_MAPPINGS[] = {
		{ "AttackCombo_0.json", "player_attack1" },
		{ "AttackCombo_1.json", "player_attack2" },
		{ "AttackCombo_2.json", "player_attack3" },
		{ "Parry.json",         "player_parry"   },
	};

	constexpr float TIMELINE_PAD_RATE = 1.05f; // 最長時刻に対する表示余白の割合.
	struct StateTracks final
	{
		const char* Selection; // アクション一覧で使う識別子.
		bool IsDodge;         // 回避用のトラックを使うか.
	};
	constexpr StateTracks STATE_TRACKS[] = {
		{ ActionTimelineSettings::ATTACK_0_FILE, false },
		{ "DodgeExecute", true },
	};
	constexpr float PLAYER_SCALE = 1.36f;
	constexpr float EDITOR_HEADER_HEIGHT = 54.0f;
	constexpr float EDITOR_TRACK_LABEL_WIDTH = 224.0f;
	constexpr float EDITOR_FRAME_SECONDS = 1.0f / 30.0f;
	constexpr float EDITOR_HANDLE_WIDTH = 8.0f;

	struct EditorRect final
	{
		float X;
		float Y;
		float Width;
		float Height;
	};

	struct EditorLayout final
	{
		float ScreenWidth;
		float ScreenHeight;
		float TimelineY;
		float TimelineHeight;
		float SidebarWidth;
		float InspectorWidth;
		float TrackRowHeight;
		EditorRect Header;
		EditorRect Sidebar;
		EditorRect Preview;
	EditorRect PreviousClipButton;
	EditorRect NextClipButton;
		EditorRect Inspector;
		EditorRect Timeline;
		EditorRect TimelineToolbar;
		EditorRect Ruler;
		EditorRect Chart;
		std::array<EditorRect, 5> TrackRows;
		EditorRect UndoButton;
		EditorRect RedoButton;
		EditorRect SaveButton;
		EditorRect ReloadButton;
		EditorRect PreviousFrameButton;
		EditorRect PlayButton;
		EditorRect NextFrameButton;
		EditorRect AddWindowButton;
		EditorRect DeleteWindowButton;
		EditorRect SnapButton;
		EditorRect ZoomOutButton;
		EditorRect ZoomInButton;
		EditorRect ZoomFitButton;
		EditorRect Dialog;
		EditorRect DialogSaveButton;
		EditorRect DialogDiscardButton;
		EditorRect DialogCancelButton;
	};

	EditorLayout MakeEditorLayout(float ScreenWidth, float ScreenHeight)
	{
		const float sidebar_width = std::clamp(ScreenWidth * 0.16f, 190.0f, 250.0f);
		const float inspector_width = std::clamp(ScreenWidth * 0.22f, 280.0f, 360.0f);
		const float timeline_height = std::clamp(ScreenHeight * 0.36f, 250.0f, 340.0f);
		const float timeline_y = std::max(EDITOR_HEADER_HEIGHT + 160.0f, ScreenHeight - timeline_height);
		const float row_height = std::max(28.0f, (ScreenHeight - timeline_y - 102.0f) / 5.0f);
		const float chart_x = EDITOR_TRACK_LABEL_WIDTH;
		const float chart_width = std::max(120.0f, ScreenWidth - chart_x - 18.0f);
		const float toolbar_y = timeline_y + 5.0f;
		const float ruler_y = timeline_y + 43.0f;
		const float tracks_y = timeline_y + 74.0f;

		EditorLayout layout{
			ScreenWidth, ScreenHeight, timeline_y, ScreenHeight - timeline_y,
			sidebar_width, inspector_width, row_height,
			{0.0f, 0.0f, ScreenWidth, EDITOR_HEADER_HEIGHT},
			{0.0f, EDITOR_HEADER_HEIGHT, sidebar_width, timeline_y - EDITOR_HEADER_HEIGHT},
			{sidebar_width, EDITOR_HEADER_HEIGHT, std::max(0.0f, ScreenWidth - sidebar_width - inspector_width), timeline_y - EDITOR_HEADER_HEIGHT},
			{sidebar_width + 126.0f, EDITOR_HEADER_HEIGHT + 5.0f, 28.0f, 24.0f},
			{sidebar_width + 438.0f, EDITOR_HEADER_HEIGHT + 5.0f, 28.0f, 24.0f},
			{ScreenWidth - inspector_width, EDITOR_HEADER_HEIGHT, inspector_width, timeline_y - EDITOR_HEADER_HEIGHT},
			{0.0f, timeline_y, ScreenWidth, ScreenHeight - timeline_y},
			{0.0f, toolbar_y, ScreenWidth, 36.0f},
			{chart_x, ruler_y, chart_width, 30.0f},
			{chart_x, tracks_y, chart_width, row_height * 5.0f},
			{},
			{ScreenWidth - 440.0f, 10.0f, 58.0f, 34.0f},
			{ScreenWidth - 375.0f, 10.0f, 58.0f, 34.0f},
			{ScreenWidth - 180.0f, 10.0f, 78.0f, 34.0f},
			{ScreenWidth - 96.0f, 10.0f, 82.0f, 34.0f},
			{16.0f, toolbar_y + 2.0f, 34.0f, 30.0f},
			{54.0f, toolbar_y + 2.0f, 64.0f, 30.0f},
			{122.0f, toolbar_y + 2.0f, 34.0f, 30.0f},
			{172.0f, toolbar_y + 2.0f, 102.0f, 30.0f},
			{280.0f, toolbar_y + 2.0f, 98.0f, 30.0f},
			{388.0f, toolbar_y + 2.0f, 88.0f, 30.0f},
			{486.0f, toolbar_y + 2.0f, 44.0f, 30.0f},
			{534.0f, toolbar_y + 2.0f, 44.0f, 30.0f},
			{582.0f, toolbar_y + 2.0f, 66.0f, 30.0f},
			{ScreenWidth * 0.5f - 228.0f, ScreenHeight * 0.5f - 112.0f, 456.0f, 224.0f},
			{ScreenWidth * 0.5f - 208.0f, ScreenHeight * 0.5f + 48.0f, 132.0f, 38.0f},
			{ScreenWidth * 0.5f - 66.0f, ScreenHeight * 0.5f + 48.0f, 132.0f, 38.0f},
			{ScreenWidth * 0.5f + 76.0f, ScreenHeight * 0.5f + 48.0f, 132.0f, 38.0f},
		};
		for (std::size_t i = 0; i < layout.TrackRows.size(); ++i) {
			layout.TrackRows[i] = {0.0f, tracks_y + static_cast<float>(i) * row_height,
				ScreenWidth, row_height};
		}
		return layout;
	}

	bool Contains(const EditorRect& Rect, float X, float Y) noexcept
	{
		return X >= Rect.X && X <= Rect.X + Rect.Width && Y >= Rect.Y && Y <= Rect.Y + Rect.Height;
	}

	const DirectX::XMFLOAT4 EDITOR_COLOR_BG{0.055f, 0.067f, 0.082f, 0.97f};
	const DirectX::XMFLOAT4 EDITOR_COLOR_PANEL{0.085f, 0.100f, 0.120f, 0.96f};
	const DirectX::XMFLOAT4 EDITOR_COLOR_PANEL_ALT{0.105f, 0.122f, 0.145f, 0.96f};
	const DirectX::XMFLOAT4 EDITOR_COLOR_EDGE{0.20f, 0.25f, 0.29f, 0.95f};
	const DirectX::XMFLOAT4 EDITOR_COLOR_TEXT{0.88f, 0.93f, 0.96f, 1.0f};
	const DirectX::XMFLOAT4 EDITOR_COLOR_MUTED{0.49f, 0.57f, 0.63f, 1.0f};
	const DirectX::XMFLOAT4 EDITOR_COLOR_CYAN{0.18f, 0.76f, 0.85f, 1.0f};
	const DirectX::XMFLOAT4 EDITOR_COLOR_BLUE{0.22f, 0.48f, 0.78f, 0.95f};
	const DirectX::XMFLOAT4 EDITOR_COLOR_GREEN{0.18f, 0.68f, 0.44f, 0.95f};
	const DirectX::XMFLOAT4 EDITOR_COLOR_AMBER{0.88f, 0.61f, 0.19f, 0.98f};
	const DirectX::XMFLOAT4 EDITOR_COLOR_RED{0.96f, 0.31f, 0.24f, 1.0f};

	#define TIMELINE_UTF8(Text) reinterpret_cast<const char*>(u8##Text)

	void DrawEditorRect(SpriteRenderer& Sprites, ID3D12Resource* pWhite,
		const EditorRect& Rect, const DirectX::XMFLOAT4& Color)
	{
		if (Rect.Width <= 0.0f || Rect.Height <= 0.0f) { return; }
		Sprites.DrawSprite2D(pWhite, Rect.X, Rect.Y, Rect.Width, Rect.Height, Color);
	}

	void DrawEditorText(TextRenderer& Text, const char* Utf8Text,
		float X, float Y, float Scale = 0.58f,
		const DirectX::XMFLOAT4& Color = EDITOR_COLOR_TEXT)
	{
		Text.DrawText2D(Utf8Text, X, Y, Scale, Color);
	}

	void DrawEditorButton(SpriteRenderer& Sprites, TextRenderer& Text, ID3D12Resource* pWhite,
		const EditorRect& Rect, const char* Label, const DirectX::XMFLOAT2& Cursor, bool IsActive = false)
	{
		const bool hovered = Contains(Rect, Cursor.x, Cursor.y);
		const DirectX::XMFLOAT4 fill = IsActive ? DirectX::XMFLOAT4{0.11f, 0.38f, 0.43f, 1.0f}
			: (hovered ? DirectX::XMFLOAT4{0.17f, 0.22f, 0.27f, 1.0f} : EDITOR_COLOR_PANEL_ALT);
		DrawEditorRect(Sprites, pWhite, Rect, fill);
		DrawEditorRect(Sprites, pWhite, {Rect.X, Rect.Y + Rect.Height - 1.0f, Rect.Width, 1.0f}, EDITOR_COLOR_EDGE);
		DrawEditorText(Text, Label, Rect.X + 8.0f, Rect.Y + (Rect.Height - 18.0f) * 0.5f, 0.54f);
	}

	EditorRect ActionButtonRect(const EditorLayout& Layout, std::size_t Index) noexcept
	{
		return {14.0f, 100.0f + static_cast<float>(Index) * 48.0f, Layout.SidebarWidth - 28.0f, 40.0f};
	}

	EditorRect InspectorRowRect(const EditorLayout& Layout, std::size_t Index) noexcept
	{
		return {Layout.Inspector.X + 14.0f, Layout.Inspector.Y + 96.0f + static_cast<float>(Index) * 50.0f,
			Layout.Inspector.Width - 28.0f, 42.0f};
	}

	EditorRect InspectorMinusRect(const EditorRect& Row) noexcept
	{
		return {Row.X + Row.Width - 72.0f, Row.Y + 5.0f, 28.0f, Row.Height - 10.0f};
	}

	EditorRect InspectorPlusRect(const EditorRect& Row) noexcept
	{
		return {Row.X + Row.Width - 36.0f, Row.Y + 5.0f, 28.0f, Row.Height - 10.0f};
	}

	float SnapTime(float Seconds, bool IsEnabled) noexcept
	{
		if (!IsEnabled) { return Seconds; }
		return std::round(Seconds / EDITOR_FRAME_SECONDS) * EDITOR_FRAME_SECONDS;
	}

	std::string FormatTime(float Seconds)
	{
		std::ostringstream stream{};
		stream << std::fixed << std::setprecision(2) << Seconds;
		return stream.str();
	}

	const char* ActionDisplayName(const std::string& FileName) noexcept
	{
		if (FileName == "AttackCombo_0.json") { return TIMELINE_UTF8("通常攻撃 01"); }
		if (FileName == "AttackCombo_1.json") { return TIMELINE_UTF8("通常攻撃 02"); }
		if (FileName == "AttackCombo_2.json") { return TIMELINE_UTF8("通常攻撃 03"); }
		if (FileName == "Parry.json") { return TIMELINE_UTF8("パリィ"); }
		if (FileName == "DodgeExecute") { return TIMELINE_UTF8("回避"); }
		return FileName.c_str();
	}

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
			A.Windows == B.Windows &&
			A.Tracks.Clip == B.Tracks.Clip &&
			A.Tracks.Speed == B.Tracks.Speed &&
			A.Tracks.Blend == B.Tracks.Blend &&
			A.Tracks.Distance == B.Tracks.Distance &&
			A.Tracks.Duration == B.Tracks.Duration &&
			A.Tracks.RushPhase == B.Tracks.RushPhase &&
			A.Tracks.InvincibleStart == B.Tracks.InvincibleStart &&
			A.Tracks.InvincibleEnd == B.Tracks.InvincibleEnd &&
			A.Tracks.UseDodgeCurve == B.Tracks.UseDodgeCurve &&
			A.OverrideMotion == B.OverrideMotion &&
			A.OverrideBlend == B.OverrideBlend &&
			A.SwordRadiusScale == B.SwordRadiusScale &&
			A.SwordShift == B.SwordShift;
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
	, m_SavedData        {}
	, m_ClipName         {}
	, m_SavedClipName    {}
	, m_SelectedWindow   { -1 }
	, m_ScrubSeconds     { 0.0f }
	, m_DragMode         { DragMode::None }
	, m_DragWindow       { -1 }
	, m_DragGrabOffset   { 0.0f }
	, m_DragStartSnapshot{}
	, m_IsSaveFailed     { false }
	, m_IsLoadFailed     { false }
	, m_IsPreviewing     { false }
	, m_IsClipReviewRequired { false }
	, m_IsPlayerModel    { false }
	, m_IsPlaying       { false }
	, m_IsStandaloneInitialized { false }
	, m_IsSnapEnabled    { true }
	, m_TimelineZoom     { 1.0f }
	, m_TimelineScrollSeconds { 0.0f }
	, m_InspectorScrollRows { 0 }
	, m_InspectorField   { InspectorField::ComboStart }
	, m_PendingAction    { PendingAction::None }
	, m_PendingFileSelection {}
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
void ActionTimelineEditor::Draw(MmdlActor& Actor, bool IsPlayerModel)
{
	m_IsPlayerModel = IsPlayerModel;
	ImGui::SetNextWindowPos(ImVec2(500.0f, 430.0f), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin(IMGUI_JP("アクションタイムライン###Action Timeline Editor"))) { ImGui::End(); return; }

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

	ImGui::BeginDisabled(IsExtendedState() && (!IsPlayerModel ||
		std::none_of(Actor.GetClips().begin(), Actor.GetClips().end(),
			[this](const auto& clip) { return clip.Name == m_ClipName; })));
	if (!m_SelectedPath.empty() && ImGui::Button(IMGUI_JP("保存")))
	{
		m_IsSaveFailed = !SaveSelected();
	}
	ImGui::EndDisabled();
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

	if (IsExtendedState())
	{
		if (IsPlayerModel) { DrawStateTracks(Actor); }
		else { ImGuiManager::Text("ステート編集とプレビューには player.mskn を選択してください."); }
	}
	if (IsDodge()) {
		ImGui::End();
		return;
	}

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
		sprintf_s(label, IMGUI_JP("判定区間 %d##select"), static_cast<int>(i));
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

	// 判定の数値編集とタイムラインのドラッグを同じプレビューへ反映する.
	if (IsExtendedState() && m_IsPreviewing) { ApplyScrub(Actor); }

	ImGui::End();
}

// 専用タイムライン画面の入力とプレビューを更新する.
void ActionTimelineEditor::UpdateStandalone(MmdlActor& Actor, bool IsPlayerModel)
{
	m_IsPlayerModel = IsPlayerModel;
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12) { return; }

	const float screen_width = static_cast<float>(p_dx12->GetBackBufferWidth());
	const float screen_height = static_cast<float>(p_dx12->GetBackBufferHeight());
	const EditorLayout layout = MakeEditorLayout(screen_width, screen_height);
	const DirectX::XMFLOAT2 cursor = Input::GetClientCursorPosition();
	const bool click = Input::IsKeyDown(VK_LBUTTON);
	const bool held = Input::IsKeyPress(VK_LBUTTON);
	const bool released = Input::IsKeyUp(VK_LBUTTON);

	if (!m_IsStandaloneInitialized)
	{
		m_IsLoadFailed = !LoadSelected(&Actor);
		m_IsStandaloneInitialized = true;
	}

	const auto request_action = [this, &Actor](PendingAction Action, const std::string& FileName)
	{
		m_IsPlaying = false;
		m_PendingAction = Action;
		m_PendingFileSelection = FileName;
		if (!IsDirty()) { ApplyPendingAction(Actor); }
	};

	if (m_PendingAction != PendingAction::None)
	{
		if (click)
		{
			if (Contains(layout.DialogSaveButton, cursor.x, cursor.y))
			{
				m_IsSaveFailed = !SaveSelected();
				if (!m_IsSaveFailed) { ApplyPendingAction(Actor); }
			}
			else if (Contains(layout.DialogDiscardButton, cursor.x, cursor.y))
			{
				ApplyPendingAction(Actor);
			}
			else if (Contains(layout.DialogCancelButton, cursor.x, cursor.y))
			{
				m_PendingAction = PendingAction::None;
				m_PendingFileSelection.clear();
			}
		}
		return;
	}

	if (Input::IsKeyDown(VK_F1)) {
		request_action(PendingAction::Exit, {});
		if (m_PendingAction == PendingAction::None) { return; }
	}
	if (m_PendingAction != PendingAction::None) { return; }

	const bool control = Input::IsKeyPress(VK_CONTROL) || Input::IsKeyPress(VK_LCONTROL) || Input::IsKeyPress(VK_RCONTROL);
	const bool shift = Input::IsKeyPress(VK_SHIFT) || Input::IsKeyPress(VK_LSHIFT) || Input::IsKeyPress(VK_RSHIFT);
	if (control && Input::IsKeyDown('Z')) {
		if (shift) { m_Commands.Redo(); }
		else { m_Commands.Undo(); }
	}
	else if (control && Input::IsKeyDown('Y')) {
		m_Commands.Redo();
	}
	else if (control && Input::IsKeyDown('S')) {
		m_IsSaveFailed = !SaveSelected();
	}

	if (!m_FileNames.empty() && click && cursor.y >= 92.0f && cursor.y < layout.TimelineY)
	{
		for (std::size_t i = 0; i < m_FileNames.size(); ++i)
		{
			if (!Contains(ActionButtonRect(layout, i), cursor.x, cursor.y) || m_FileNames[i] == m_SelectedFile) { continue; }
			request_action(PendingAction::SelectFile, m_FileNames[i]);
			break;
		}
	}

	if (click && Contains(layout.UndoButton, cursor.x, cursor.y)) { m_Commands.Undo(); }
	else if (click && Contains(layout.RedoButton, cursor.x, cursor.y)) { m_Commands.Redo(); }
	else if (click && Contains(layout.SaveButton, cursor.x, cursor.y)) { m_IsSaveFailed = !SaveSelected(); }
	else if (click && Contains(layout.ReloadButton, cursor.x, cursor.y)) { request_action(PendingAction::Reload, {}); }
	else if (IsExtendedState() && click && Contains(layout.PreviousClipButton, cursor.x, cursor.y)) { CycleClip(Actor, -1); }
	else if (IsExtendedState() && click && Contains(layout.NextClipButton, cursor.x, cursor.y)) { CycleClip(Actor, 1); }

	if (click && Contains(layout.PreviousFrameButton, cursor.x, cursor.y))
	{
		m_IsPlaying = false;
		m_IsPreviewing = true;
		m_ScrubSeconds = std::max(0.0f, m_ScrubSeconds - EDITOR_FRAME_SECONDS);
		ApplyScrub(Actor);
	}
	else if (click && Contains(layout.PlayButton, cursor.x, cursor.y))
	{
		m_IsPlaying = !m_IsPlaying;
		m_IsPreviewing = true;
		if (m_IsPlaying)
		{
			m_ScrubSeconds = 0.0f;
			Actor.PlayAnimation(m_ClipName);
			Actor.ClearAnimationCrossFade();
			Actor.SetCurrentFrame(0.0f);
			Actor.Update();
			const float blend = IsDodge() || m_Data.OverrideBlend ? m_Data.Tracks.Blend : 0.2f;
			Actor.SetNextAnimationBlendDuration(blend);
			Actor.PlayAnimation(m_ClipName);
			ApplyScrub(Actor);
		}
	}
	else if (click && Contains(layout.NextFrameButton, cursor.x, cursor.y))
	{
		m_IsPlaying = false;
		m_IsPreviewing = true;
		m_ScrubSeconds += EDITOR_FRAME_SECONDS;
		ApplyScrub(Actor);
	}
	else if (!IsDodge() && click && Contains(layout.AddWindowButton, cursor.x, cursor.y))
	{
		const SettingsData previous = m_Data;
		m_Data.Windows.push_back({m_ScrubSeconds, std::min(0.1f, std::max(0.01f, TimeMax() - m_ScrubSeconds))});
		m_SelectedWindow = static_cast<int>(m_Data.Windows.size()) - 1;
		m_InspectorField = InspectorField::WindowStart;
		try {
			m_Commands.Execute(std::make_unique<TimelineStateCommand>(this, previous, m_Data, "判定区間追加"));
		}
		catch (...) { m_Data = previous; m_SelectedWindow = -1; throw; }
	}
	else if (click && Contains(layout.DeleteWindowButton, cursor.x, cursor.y) &&
		m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size()))
	{
		const SettingsData previous = m_Data;
		m_Data.Windows.erase(m_Data.Windows.begin() + m_SelectedWindow);
		m_SelectedWindow = -1;
		try {
			m_Commands.Execute(std::make_unique<TimelineStateCommand>(this, previous, m_Data, "判定区間削除"));
		}
		catch (...) { m_Data = previous; throw; }
	}
	else if (click && Contains(layout.SnapButton, cursor.x, cursor.y)) { m_IsSnapEnabled = !m_IsSnapEnabled; }
	else if (click && Contains(layout.ZoomOutButton, cursor.x, cursor.y)) { m_TimelineZoom = std::max(1.0f, m_TimelineZoom / 1.25f); }
	else if (click && Contains(layout.ZoomInButton, cursor.x, cursor.y)) { m_TimelineZoom = std::min(12.0f, m_TimelineZoom * 1.25f); }
	else if (click && Contains(layout.ZoomFitButton, cursor.x, cursor.y)) { m_TimelineZoom = 1.0f; m_TimelineScrollSeconds = 0.0f; }

	std::array<InspectorField, 10> inspector_fields{};
	const std::size_t inspector_count = GetInspectorFields(inspector_fields);
	const std::size_t inspector_visible = static_cast<std::size_t>(std::max(1.0f,
		std::floor((layout.Inspector.Height - 142.0f) / 50.0f)));
	m_InspectorScrollRows = std::clamp(m_InspectorScrollRows, 0,
		std::max(0, static_cast<int>(inspector_count) - static_cast<int>(inspector_visible)));
	for (std::size_t i = 0; click && i < inspector_count; ++i)
	{
		if (i < static_cast<std::size_t>(m_InspectorScrollRows) ||
			i >= static_cast<std::size_t>(m_InspectorScrollRows) + inspector_visible) { continue; }
		const EditorRect row = InspectorRowRect(layout, i - static_cast<std::size_t>(m_InspectorScrollRows));
		if (Contains(InspectorMinusRect(row), cursor.x, cursor.y)) {
			m_InspectorField = inspector_fields[i];
			AdjustInspectorValue(Actor, -1.0f);
			break;
		}
		if (Contains(InspectorPlusRect(row), cursor.x, cursor.y)) {
			m_InspectorField = inspector_fields[i];
			AdjustInspectorValue(Actor, 1.0f);
			break;
		}
		if (Contains(row, cursor.x, cursor.y)) { m_InspectorField = inspector_fields[i]; }
	}

	const float end = IsDodge() ? m_Data.Tracks.Duration : m_Data.ComboEndTime;
	const float time_max = TimeMax();
	const float visible_time = std::max(0.1f, time_max / m_TimelineZoom);
	const auto time_to_x = [&layout, visible_time, this](float Time)
	{
		return layout.Chart.X + ((Time - m_TimelineScrollSeconds) / visible_time) * layout.Chart.Width;
	};
	const auto x_to_time = [&layout, visible_time, this](float X)
	{
		return m_TimelineScrollSeconds + ((X - layout.Chart.X) / layout.Chart.Width) * visible_time;
	};
	const int wheel = Input::GetWheelDirection();
	if (wheel != 0 && Contains(layout.Inspector, cursor.x, cursor.y))
	{
		m_InspectorScrollRows += wheel > 0 ? -1 : 1;
		m_InspectorScrollRows = std::clamp(m_InspectorScrollRows, 0,
			std::max(0, static_cast<int>(inspector_count) - static_cast<int>(inspector_visible)));
		Input::SetWheelDirection(0);
	}
	else if (wheel != 0 && Contains(layout.Chart, cursor.x, cursor.y))
	{
		if (shift)
		{
			m_TimelineScrollSeconds += static_cast<float>(wheel) * visible_time * 0.12f;
		}
		else
		{
			const float anchor_time = x_to_time(cursor.x);
			const float anchor_ratio = std::clamp((cursor.x - layout.Chart.X) / layout.Chart.Width, 0.0f, 1.0f);
			m_TimelineZoom = std::clamp(m_TimelineZoom * (wheel > 0 ? 1.2f : 1.0f / 1.2f), 1.0f, 12.0f);
			const float next_visible = std::max(0.1f, time_max / m_TimelineZoom);
			m_TimelineScrollSeconds = anchor_time - anchor_ratio * next_visible;
		}
		Input::SetWheelDirection(0);
	}
	else if (wheel != 0 && !Contains(layout.Preview, cursor.x, cursor.y)) { Input::SetWheelDirection(0); }

	const bool clicked_time_area = click && (Contains(layout.Ruler, cursor.x, cursor.y) ||
		std::any_of(layout.TrackRows.begin(), layout.TrackRows.end(), [&cursor](const EditorRect& row) {
			return cursor.y >= row.Y && cursor.y <= row.Y + row.Height;
		}));
	if (clicked_time_area && cursor.x >= layout.Chart.X && cursor.x <= layout.Chart.X + layout.Chart.Width)
	{
		const float time = x_to_time(cursor.x);
		m_DragMode = DragMode::Scrub;
		m_DragWindow = -1;
		m_IsPlaying = false;
		m_IsPreviewing = true;
		for (std::size_t row = 0; row < layout.TrackRows.size(); ++row)
		{
			if (cursor.y < layout.TrackRows[row].Y || cursor.y > layout.TrackRows[row].Y + layout.TrackRows[row].Height) { continue; }
			if (row == 1) { m_InspectorField = InspectorField::MovementDistance; }
			if (row == 2)
			{
				for (std::size_t i = 0; i < m_Data.Windows.size(); ++i)
				{
					const WindowParam& window = m_Data.Windows[i];
					const float start_x = time_to_x(window.Start);
					const float end_x = time_to_x(window.Start + window.Duration);
					if (std::abs(cursor.x - start_x) <= EDITOR_HANDLE_WIDTH) {
						m_DragMode = DragMode::ResizeWindowStart;
						m_DragWindow = static_cast<int>(i);
						m_DragGrabOffset = window.Start + window.Duration;
						m_SelectedWindow = static_cast<int>(i);
						m_InspectorField = InspectorField::WindowStart;
						break;
					}
					if (std::abs(cursor.x - end_x) <= EDITOR_HANDLE_WIDTH) {
						m_DragMode = DragMode::ResizeWindow;
						m_DragWindow = static_cast<int>(i);
						m_SelectedWindow = static_cast<int>(i);
						m_InspectorField = InspectorField::WindowDuration;
						break;
					}
					if (cursor.x > start_x && cursor.x < end_x) {
						m_DragMode = DragMode::MoveWindow;
						m_DragWindow = static_cast<int>(i);
						m_DragGrabOffset = time - window.Start;
						m_SelectedWindow = static_cast<int>(i);
						m_InspectorField = InspectorField::WindowStart;
						break;
					}
				}
			}
			else if (row == 3)
			{
				const float combo_start_x = time_to_x(m_Data.ComboStartTime);
				const float combo_end_x = time_to_x(m_Data.ComboEndTime);
				const float min_time_x = time_to_x(m_Data.MinComboTransTime);
				if (std::abs(cursor.x - combo_start_x) <= EDITOR_HANDLE_WIDTH) {
					m_DragMode = DragMode::MoveComboStart;
					m_InspectorField = InspectorField::ComboStart;
				}
				else if (std::abs(cursor.x - combo_end_x) <= EDITOR_HANDLE_WIDTH) {
					m_DragMode = DragMode::MoveComboEnd;
					m_InspectorField = InspectorField::ComboEnd;
				}
				else if (std::abs(cursor.x - min_time_x) <= EDITOR_HANDLE_WIDTH) {
					m_DragMode = DragMode::MoveMinTrans;
					m_InspectorField = InspectorField::MinComboTime;
				}
				else if (cursor.x >= combo_start_x && cursor.x <= combo_end_x) {
					m_InspectorField = InspectorField::ComboStart;
				}
			}
			else if (row == 4 && IsDodge())
			{
				const float invincible_start_x = time_to_x(m_Data.Tracks.InvincibleStart);
				const float invincible_end_x = time_to_x(m_Data.Tracks.InvincibleEnd);
				if (std::abs(cursor.x - invincible_start_x) <= EDITOR_HANDLE_WIDTH) {
					m_DragMode = DragMode::MoveInvincibilityStart;
					m_InspectorField = InspectorField::InvincibleStart;
				}
				else if (std::abs(cursor.x - invincible_end_x) <= EDITOR_HANDLE_WIDTH) {
					m_DragMode = DragMode::MoveInvincibilityEnd;
					m_InspectorField = InspectorField::InvincibleEnd;
				}
			}
			break;
		}
		if (m_DragMode != DragMode::Scrub) {
			try { m_DragStartSnapshot = m_Data; }
			catch (...) { m_DragMode = DragMode::None; throw; }
		}
		m_ScrubSeconds = std::clamp(SnapTime(time, m_IsSnapEnabled), 0.0f, end);
		Actor.ClearAnimationCrossFade();
		ApplyScrub(Actor);
	}

	if (m_DragMode != DragMode::None && held &&
		(m_DragMode == DragMode::Scrub || cursor.x >= layout.Chart.X))
	{
		const float time = std::clamp(SnapTime(x_to_time(cursor.x), m_IsSnapEnabled), 0.0f, time_max);
		switch (m_DragMode)
		{
		case DragMode::Scrub:
			m_ScrubSeconds = std::clamp(time, 0.0f, end);
			ApplyScrub(Actor);
			break;
		case DragMode::MoveWindow:
			if (m_DragWindow >= 0 && m_DragWindow < static_cast<int>(m_Data.Windows.size())) {
				WindowParam& window = m_Data.Windows[static_cast<std::size_t>(m_DragWindow)];
				window.Start = std::clamp(time - m_DragGrabOffset, 0.0f, std::max(0.0f, m_Data.ComboEndTime - window.Duration));
			}
			break;
		case DragMode::ResizeWindowStart:
			if (m_DragWindow >= 0 && m_DragWindow < static_cast<int>(m_Data.Windows.size())) {
				WindowParam& window = m_Data.Windows[static_cast<std::size_t>(m_DragWindow)];
				window.Start = std::clamp(time, 0.0f, m_DragGrabOffset - 0.01f);
				window.Duration = m_DragGrabOffset - window.Start;
			}
			break;
		case DragMode::ResizeWindow:
			if (m_DragWindow >= 0 && m_DragWindow < static_cast<int>(m_Data.Windows.size())) {
				WindowParam& window = m_Data.Windows[static_cast<std::size_t>(m_DragWindow)];
				window.Duration = std::clamp(time - window.Start, 0.01f, std::max(0.01f, m_Data.ComboEndTime - window.Start));
			}
			break;
		case DragMode::MoveComboStart:
			m_Data.ComboStartTime = std::clamp(time, 0.0f, m_Data.MinComboTransTime);
			break;
		case DragMode::MoveComboEnd:
			m_Data.ComboEndTime = std::max(m_Data.MinComboTransTime, time);
			break;
		case DragMode::MoveMinTrans:
			m_Data.MinComboTransTime = std::clamp(time, m_Data.ComboStartTime, m_Data.ComboEndTime);
			break;
		case DragMode::MoveInvincibilityStart:
			m_Data.Tracks.InvincibleStart = std::clamp(time, 0.0f, m_Data.Tracks.InvincibleEnd);
			break;
		case DragMode::MoveInvincibilityEnd:
			m_Data.Tracks.InvincibleEnd = std::clamp(time, m_Data.Tracks.InvincibleStart, m_Data.Tracks.Duration);
			break;
		default:
			break;
		}
		ClampSettings(m_Data);
		if (m_DragMode != DragMode::Scrub) { m_IsPreviewing = true; }
		ApplyScrub(Actor);
	}

	if (released && m_DragMode != DragMode::None) { CommitDrag(); }

	if (!control && Input::IsKeyDown(VK_SPACE))
	{
		m_IsPlaying = !m_IsPlaying;
		m_IsPreviewing = true;
		if (m_IsPlaying) { m_ScrubSeconds = 0.0f; }
	}
	if (!control && Input::IsKeyDown(VK_LEFT)) {
		m_IsPlaying = false;
		m_IsPreviewing = true;
		m_ScrubSeconds = std::max(0.0f, m_ScrubSeconds - EDITOR_FRAME_SECONDS);
		ApplyScrub(Actor);
	}
	if (!control && Input::IsKeyDown(VK_RIGHT)) {
		m_IsPlaying = false;
		m_IsPreviewing = true;
		m_ScrubSeconds = std::min(end, m_ScrubSeconds + EDITOR_FRAME_SECONDS);
		ApplyScrub(Actor);
	}
	if (Input::IsKeyDown(VK_DELETE) && m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size()))
	{
		const SettingsData previous = m_Data;
		m_Data.Windows.erase(m_Data.Windows.begin() + m_SelectedWindow);
		m_SelectedWindow = -1;
		try {
			m_Commands.Execute(std::make_unique<TimelineStateCommand>(this, previous, m_Data, "判定区間削除"));
		}
		catch (...) { m_Data = previous; throw; }
	}

	const float delta = GameTime::GetDeltaTime();
	if (m_IsPlaying && std::isfinite(delta) && delta > 0.0f)
	{
		m_ScrubSeconds += delta;
		if (m_ScrubSeconds >= end) { m_ScrubSeconds = end; m_IsPlaying = false; }
		m_IsPreviewing = true;
		ApplyScrub(Actor);
	}
	m_ScrubSeconds = std::clamp(m_ScrubSeconds, 0.0f, end);
	const float final_visible_time = std::max(0.1f, time_max / m_TimelineZoom);
	m_TimelineScrollSeconds = std::clamp(m_TimelineScrollSeconds, 0.0f, std::max(0.0f, time_max - final_visible_time));
	if (m_IsPreviewing) { ApplyScrub(Actor); }
}

// 未保存の変更を確認したあと、選択・再読込・終了を実行する.
void ActionTimelineEditor::ApplyPendingAction(MmdlActor& Actor)
{
	const PendingAction action = m_PendingAction;
	const std::string target_file = m_PendingFileSelection;
	m_PendingAction = PendingAction::None;
	m_PendingFileSelection.clear();
	m_IsSaveFailed = false;

	if (action == PendingAction::SelectFile)
	{
		const std::string previous = m_SelectedFile;
		m_SelectedFile = target_file;
		m_IsLoadFailed = !LoadSelected(&Actor);
		if (m_IsLoadFailed) { m_SelectedFile = previous; }
		else { m_IsSaveFailed = false; }
		return;
	}
	if (action == PendingAction::Reload)
	{
		m_IsLoadFailed = !ScanFiles() || !LoadSelected(&Actor);
		if (!m_IsLoadFailed) { m_IsSaveFailed = false; }
		return;
	}
	if (action == PendingAction::Exit)
	{
		if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
			p_scene_manager->LoadScene(SceneManager::eList::MainScene);
		}
	}
}

// 右側インスペクターに表示する項目を固定配列へ並べる.
std::size_t ActionTimelineEditor::GetInspectorFields(std::array<InspectorField, 10>& OutFields) const noexcept
{
	std::size_t count = 0;
	const auto add = [&OutFields, &count](InspectorField Field) {
		if (count < OutFields.size()) { OutFields[count++] = Field; }
	};

	if (IsDodge())
	{
		add(InspectorField::ComboEnd);
		add(InspectorField::InvincibleStart);
		add(InspectorField::InvincibleEnd);
		add(InspectorField::MovementDistance);
		add(InspectorField::PlaybackSpeed);
		return count;
	}

	if (m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size()))
	{
		add(InspectorField::WindowStart);
		add(InspectorField::WindowDuration);
		if (IsExtendedState()) { add(InspectorField::PlaybackSpeed); }
		return count;
	}

	add(InspectorField::ComboStart);
	add(InspectorField::MinComboTime);
	add(InspectorField::ComboEnd);
	if (IsExtendedState())
	{
		add(InspectorField::PlaybackSpeed);
		add(InspectorField::MovementDistance);
		add(InspectorField::RushPhase);
		add(InspectorField::BlendDuration);
		add(InspectorField::SwordRadius);
		add(InspectorField::SwordShift);
	}
	return count;
}

// インスペクター項目の現在値を取得する.
float ActionTimelineEditor::GetInspectorValue(InspectorField Field) const noexcept
{
	switch (Field)
	{
	case InspectorField::ComboStart: return m_Data.ComboStartTime;
	case InspectorField::MinComboTime: return m_Data.MinComboTransTime;
	case InspectorField::ComboEnd: return IsDodge() ? m_Data.Tracks.Duration : m_Data.ComboEndTime;
	case InspectorField::WindowStart:
		return m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size())
			? m_Data.Windows[static_cast<std::size_t>(m_SelectedWindow)].Start : 0.0f;
	case InspectorField::WindowDuration:
		return m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size())
			? m_Data.Windows[static_cast<std::size_t>(m_SelectedWindow)].Duration : 0.0f;
	case InspectorField::InvincibleStart: return m_Data.Tracks.InvincibleStart;
	case InspectorField::InvincibleEnd: return m_Data.Tracks.InvincibleEnd;
	case InspectorField::MovementDistance: return m_Data.Tracks.Distance;
	case InspectorField::RushPhase: return m_Data.Tracks.RushPhase;
	case InspectorField::PlaybackSpeed: return m_Data.Tracks.Speed;
	case InspectorField::BlendDuration: return m_Data.Tracks.Blend;
	case InspectorField::SwordRadius: return m_Data.SwordRadiusScale;
	case InspectorField::SwordShift: return m_Data.SwordShift;
	default: return 0.0f;
	}
}

// インスペクター項目の表示名を取得する.
const char* ActionTimelineEditor::GetInspectorLabel(InspectorField Field) const noexcept
{
	switch (Field)
	{
	case InspectorField::ComboStart: return TIMELINE_UTF8("コンボ受付開始");
	case InspectorField::MinComboTime: return TIMELINE_UTF8("次段へ遷移できる時刻");
	case InspectorField::ComboEnd: return IsDodge() ? TIMELINE_UTF8("回避時間") : TIMELINE_UTF8("アクション終了");
	case InspectorField::WindowStart: return TIMELINE_UTF8("判定開始");
	case InspectorField::WindowDuration: return TIMELINE_UTF8("判定の長さ");
	case InspectorField::InvincibleStart: return TIMELINE_UTF8("無敵開始");
	case InspectorField::InvincibleEnd: return TIMELINE_UTF8("無敵終了");
	case InspectorField::MovementDistance: return TIMELINE_UTF8("移動距離");
	case InspectorField::RushPhase: return TIMELINE_UTF8("踏み込み割合");
	case InspectorField::PlaybackSpeed: return TIMELINE_UTF8("再生倍率");
	case InspectorField::BlendDuration: return TIMELINE_UTF8("切り替え時間");
	case InspectorField::SwordRadius: return TIMELINE_UTF8("剣判定の太さ");
	case InspectorField::SwordShift: return TIMELINE_UTF8("判定位置のずらし");
	default: return "";
	}
}

// インスペクター値の変更をUndo可能な操作として記録する.
void ActionTimelineEditor::AdjustInspectorValue(MmdlActor& Actor, float Direction)
{
	const SettingsData previous = m_Data;
	const bool coarse = Input::IsKeyPress(VK_SHIFT) || Input::IsKeyPress(VK_LSHIFT) || Input::IsKeyPress(VK_RSHIFT);
	const float frame_step = coarse ? 0.1f : EDITOR_FRAME_SECONDS;
	const float small_step = coarse ? 0.25f : 0.05f;
	switch (m_InspectorField)
	{
	case InspectorField::ComboStart: m_Data.ComboStartTime += frame_step * Direction; break;
	case InspectorField::MinComboTime: m_Data.MinComboTransTime += frame_step * Direction; break;
	case InspectorField::ComboEnd:
		if (IsDodge()) {
			m_Data.Tracks.Duration = std::clamp(m_Data.Tracks.Duration + frame_step * Direction, 0.05f, 5.0f);
			m_Data.ComboEndTime = m_Data.Tracks.Duration;
			m_Data.Tracks.InvincibleStart = std::min(m_Data.Tracks.InvincibleStart, m_Data.Tracks.Duration);
			m_Data.Tracks.InvincibleEnd = std::min(m_Data.Tracks.InvincibleEnd, m_Data.Tracks.Duration);
		}
		else { m_Data.ComboEndTime += frame_step * Direction; }
		break;
	case InspectorField::WindowStart:
		if (m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size())) {
			WindowParam& window = m_Data.Windows[static_cast<std::size_t>(m_SelectedWindow)];
			window.Start += frame_step * Direction;
		}
		break;
	case InspectorField::WindowDuration:
		if (m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size())) {
			WindowParam& window = m_Data.Windows[static_cast<std::size_t>(m_SelectedWindow)];
			window.Duration += frame_step * Direction;
		}
		break;
	case InspectorField::InvincibleStart:
		m_Data.Tracks.InvincibleStart += frame_step * Direction;
		break;
	case InspectorField::InvincibleEnd:
		m_Data.Tracks.InvincibleEnd += frame_step * Direction;
		break;
	case InspectorField::MovementDistance:
		m_Data.Tracks.Distance = std::clamp(m_Data.Tracks.Distance + (coarse ? 1.0f : 0.1f) * Direction, 0.0f, 100.0f);
		m_Data.OverrideMotion = !IsDodge();
		break;
	case InspectorField::RushPhase:
		m_Data.Tracks.RushPhase = std::clamp(m_Data.Tracks.RushPhase + small_step * Direction, 0.1f, 1.0f);
		m_Data.OverrideMotion = true;
		break;
	case InspectorField::PlaybackSpeed:
		m_Data.Tracks.Speed = std::clamp(m_Data.Tracks.Speed + small_step * Direction, 0.01f, 60.0f);
		break;
	case InspectorField::BlendDuration:
		m_Data.Tracks.Blend = std::clamp(m_Data.Tracks.Blend + (coarse ? 0.025f : 0.005f) * Direction, 0.001f, 0.2f);
		m_Data.OverrideBlend = true;
		break;
	case InspectorField::SwordRadius:
		m_Data.SwordRadiusScale = std::clamp(m_Data.SwordRadiusScale + small_step * Direction, 0.1f, 4.0f);
		break;
	case InspectorField::SwordShift:
		m_Data.SwordShift = std::clamp(m_Data.SwordShift + small_step * Direction, -1.0f, 1.0f);
		break;
	default:
		return;
	}
	ClampSettings(m_Data);
	if (IsDodge()) {
		m_Data.Tracks.InvincibleStart = std::clamp(m_Data.Tracks.InvincibleStart, 0.0f, m_Data.Tracks.Duration);
		m_Data.Tracks.InvincibleEnd = std::clamp(m_Data.Tracks.InvincibleEnd,
			m_Data.Tracks.InvincibleStart, m_Data.Tracks.Duration);
	}
	if (SettingsEquals(previous, m_Data)) { return; }
	try {
		m_Commands.Execute(std::make_unique<TimelineStateCommand>(this, previous, m_Data, "数値調整"));
	}
	catch (...) { m_Data = previous; throw; }
	m_IsPlaying = false;
	m_IsPreviewing = true;
	ApplyScrub(Actor);
}

// アニメーションクリップを切り替え、操作をUndo履歴へ記録する.
void ActionTimelineEditor::CycleClip(MmdlActor& Actor, int Direction)
{
	if (!IsExtendedState() || Direction == 0) { return; }
	const auto& clips = Actor.GetClips();
	if (clips.empty()) { return; }

	const auto current = std::find_if(clips.begin(), clips.end(), [this](const auto& clip) {
		return clip.Name == m_ClipName;
	});
	const int current_index = current == clips.end() ? -1 : static_cast<int>(current - clips.begin());
	int next_index = 0;
	if (Direction < 0) {
		next_index = current_index <= 0 ? static_cast<int>(clips.size()) - 1 : current_index - 1;
	}
	else {
		next_index = current_index < 0 ? 0 : (current_index + 1) % static_cast<int>(clips.size());
	}
	if (next_index == current_index) { return; }

	const SettingsData previous = m_Data;
	m_ClipName = clips[static_cast<std::size_t>(next_index)].Name;
	m_Data.Tracks.Clip = m_ClipName;
	try {
		m_Commands.Execute(std::make_unique<TimelineStateCommand>(this, previous, m_Data, "アニメーションクリップ変更"));
	}
	catch (...) {
		m_Data = previous;
		m_ClipName = m_Data.Tracks.Clip;
		throw;
	}
	m_IsClipReviewRequired = true;
	m_IsPlaying = false;
	m_IsPreviewing = true;
	ApplyScrub(Actor);
}

// 動画編集ソフトに近い専用レイアウトでタイムラインを描画する.
void ActionTimelineEditor::DrawStandalone(SpriteRenderer& Sprites, TextRenderer& Text, ID3D12Resource* pWhiteTexture) const
{
	if (!pWhiteTexture) { return; }
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12) { return; }
	const DirectX::XMFLOAT2 cursor = Input::GetClientCursorPosition();
	const float screen_width = static_cast<float>(p_dx12->GetBackBufferWidth());
	const float screen_height = static_cast<float>(p_dx12->GetBackBufferHeight());
	const EditorLayout layout = MakeEditorLayout(screen_width, screen_height);
	const float time_max = TimeMax();
	const float visible_time = std::max(0.1f, time_max / m_TimelineZoom);
	const float end = IsDodge() ? m_Data.Tracks.Duration : m_Data.ComboEndTime;
	const auto time_to_x = [&layout, visible_time, this](float Time)
	{
		return layout.Chart.X + ((Time - m_TimelineScrollSeconds) / visible_time) * layout.Chart.Width;
	};

	DrawEditorRect(Sprites, pWhiteTexture, layout.Header, EDITOR_COLOR_BG);
	DrawEditorRect(Sprites, pWhiteTexture, {0.0f, layout.Header.Height - 1.0f, screen_width, 1.0f}, EDITOR_COLOR_EDGE);
	DrawEditorText(Text, TIMELINE_UTF8("閃斬  /  ACTION TIMELINE"), 20.0f, 15.0f, 0.72f, EDITOR_COLOR_CYAN);
	DrawEditorText(Text, ActionDisplayName(m_SelectedFile), 290.0f, 17.0f, 0.62f);
	const char* save_state = IsDirty() ? TIMELINE_UTF8("未保存") : TIMELINE_UTF8("保存済み");
	DrawEditorText(Text, save_state, screen_width - 560.0f, 19.0f, 0.54f,
		IsDirty() ? EDITOR_COLOR_AMBER : EDITOR_COLOR_MUTED);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.UndoButton, "戻す", cursor, false);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.RedoButton, "やり直す", cursor, false);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.SaveButton, TIMELINE_UTF8("保存"), cursor, IsDirty());
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.ReloadButton, TIMELINE_UTF8("再読込"), cursor, false);

	DrawEditorRect(Sprites, pWhiteTexture, layout.Sidebar, EDITOR_COLOR_PANEL);
	DrawEditorRect(Sprites, pWhiteTexture, {layout.SidebarWidth - 1.0f, layout.Sidebar.Y, 1.0f, layout.Sidebar.Height}, EDITOR_COLOR_EDGE);
	DrawEditorText(Text, TIMELINE_UTF8("アクション"), 18.0f, 70.0f, 0.58f, EDITOR_COLOR_MUTED);
	for (std::size_t i = 0; i < m_FileNames.size(); ++i)
	{
		const EditorRect row = ActionButtonRect(layout, i);
		const bool selected = m_FileNames[i] == m_SelectedFile;
		DrawEditorButton(Sprites, Text, pWhiteTexture, row, ActionDisplayName(m_FileNames[i]), cursor, selected);
		if (selected) {
			DrawEditorRect(Sprites, pWhiteTexture, {row.X, row.Y, 3.0f, row.Height}, EDITOR_COLOR_CYAN);
		}
	}
	DrawEditorText(Text, TIMELINE_UTF8("F1  戻る"), 18.0f, layout.TimelineY - 28.0f, 0.52f, EDITOR_COLOR_MUTED);

	DrawEditorRect(Sprites, pWhiteTexture, layout.Preview,
		{0.04f, 0.05f, 0.065f, 0.16f});
	DrawEditorRect(Sprites, pWhiteTexture, {layout.Preview.X, layout.Preview.Y, layout.Preview.Width, 34.0f},
		{0.05f, 0.07f, 0.09f, 0.82f});
	DrawEditorText(Text, TIMELINE_UTF8("3D プレビュー"), layout.Preview.X + 18.0f, layout.Preview.Y + 10.0f, 0.54f);
	if (IsExtendedState()) {
		DrawEditorButton(Sprites, Text, pWhiteTexture, layout.PreviousClipButton, "<", cursor, false);
	}
	DrawEditorText(Text, m_ClipName.empty() ? "--" : m_ClipName.c_str(),
		layout.Preview.X + 164.0f, layout.Preview.Y + 10.0f, 0.54f, EDITOR_COLOR_CYAN);
	if (IsExtendedState()) {
		DrawEditorButton(Sprites, Text, pWhiteTexture, layout.NextClipButton, ">", cursor, false);
	}
	if (m_IsClipReviewRequired) {
		DrawEditorText(Text, TIMELINE_UTF8("クリップ変更後: 判定時刻と姿勢を確認してください"),
			layout.Preview.X + 18.0f, layout.Preview.Y + 50.0f, 0.56f, EDITOR_COLOR_AMBER);
	}

	DrawEditorRect(Sprites, pWhiteTexture, layout.Inspector, EDITOR_COLOR_PANEL);
	DrawEditorRect(Sprites, pWhiteTexture, {layout.Inspector.X, layout.Inspector.Y, 1.0f, layout.Inspector.Height}, EDITOR_COLOR_EDGE);
	DrawEditorText(Text, TIMELINE_UTF8("インスペクター"), layout.Inspector.X + 16.0f, layout.Inspector.Y + 16.0f, 0.60f);
	DrawEditorText(Text, ActionDisplayName(m_SelectedFile), layout.Inspector.X + 16.0f,
		layout.Inspector.Y + 48.0f, 0.52f, EDITOR_COLOR_MUTED);
	std::array<InspectorField, 10> inspector_fields{};
	const std::size_t inspector_count = GetInspectorFields(inspector_fields);
	const std::size_t inspector_visible = static_cast<std::size_t>(std::max(1.0f,
		std::floor((layout.Inspector.Height - 142.0f) / 50.0f)));
	const std::size_t inspector_first = static_cast<std::size_t>(std::clamp(m_InspectorScrollRows, 0,
		std::max(0, static_cast<int>(inspector_count) - static_cast<int>(inspector_visible))));
	const std::size_t inspector_last = std::min(inspector_count, inspector_first + inspector_visible);
	for (std::size_t i = inspector_first; i < inspector_last; ++i)
	{
		const EditorRect row = InspectorRowRect(layout, i - inspector_first);
		const bool selected = inspector_fields[i] == m_InspectorField;
		DrawEditorRect(Sprites, pWhiteTexture, row, selected ? EDITOR_COLOR_PANEL_ALT : DirectX::XMFLOAT4{0.075f, 0.088f, 0.105f, 0.96f});
		DrawEditorText(Text, GetInspectorLabel(inspector_fields[i]), row.X + 8.0f, row.Y + 4.0f, 0.48f,
			selected ? EDITOR_COLOR_CYAN : EDITOR_COLOR_MUTED);
		DrawEditorText(Text, FormatTime(GetInspectorValue(inspector_fields[i])).c_str(), row.X + 8.0f, row.Y + 21.0f,
			0.48f, EDITOR_COLOR_TEXT);
		DrawEditorButton(Sprites, Text, pWhiteTexture, InspectorMinusRect(row), "-", cursor, false);
		DrawEditorButton(Sprites, Text, pWhiteTexture, InspectorPlusRect(row), "+", cursor, false);
	}
	if (inspector_count == 0) { DrawEditorText(Text, TIMELINE_UTF8("編集項目がありません"), layout.Inspector.X + 16.0f, layout.Inspector.Y + 100.0f, 0.5f, EDITOR_COLOR_MUTED); }
	if (m_IsClipReviewRequired) {
		DrawEditorText(Text, TIMELINE_UTF8("クリップ変更後は判定時刻も確認"), layout.Inspector.X + 16.0f,
			layout.Inspector.Y + layout.Inspector.Height - 68.0f, 0.48f, EDITOR_COLOR_AMBER);
	}
	if (m_IsSaveFailed) {
		DrawEditorText(Text, TIMELINE_UTF8("保存できませんでした"), layout.Inspector.X + 16.0f,
			layout.Inspector.Y + layout.Inspector.Height - 42.0f, 0.48f, EDITOR_COLOR_RED);
	}
	if (m_IsLoadFailed) {
		DrawEditorText(Text, TIMELINE_UTF8("読み込みに失敗しました"), layout.Inspector.X + 16.0f,
			layout.Inspector.Y + layout.Inspector.Height - 20.0f, 0.48f, EDITOR_COLOR_RED);
	}

	DrawEditorRect(Sprites, pWhiteTexture, layout.Timeline, EDITOR_COLOR_BG);
	DrawEditorRect(Sprites, pWhiteTexture, {0.0f, layout.Timeline.Y, screen_width, 1.0f}, EDITOR_COLOR_EDGE);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.PreviousFrameButton, "<<", cursor, false);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.PlayButton,
		m_IsPlaying ? TIMELINE_UTF8("一時停止") : TIMELINE_UTF8("再生"), cursor, m_IsPlaying);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.NextFrameButton, ">>", cursor, false);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.AddWindowButton,
		IsDodge() ? TIMELINE_UTF8("攻撃判定なし") : TIMELINE_UTF8("＋ 判定区間"), cursor, false);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.DeleteWindowButton, TIMELINE_UTF8("選択を削除"), cursor, false);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.SnapButton,
		m_IsSnapEnabled ? TIMELINE_UTF8("吸着 ON") : TIMELINE_UTF8("吸着 OFF"), cursor, m_IsSnapEnabled);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.ZoomOutButton, "-", cursor, false);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.ZoomInButton, "+", cursor, false);
	DrawEditorButton(Sprites, Text, pWhiteTexture, layout.ZoomFitButton, TIMELINE_UTF8("全体表示"), cursor, false);
	DrawEditorText(Text, (FormatTime(m_ScrubSeconds) + " s").c_str(), 668.0f, layout.TimelineY + 14.0f, 0.52f, EDITOR_COLOR_CYAN);
	DrawEditorText(Text, ("ZOOM x" + FormatTime(m_TimelineZoom)).c_str(), 656.0f, layout.TimelineY + 47.0f, 0.45f, EDITOR_COLOR_MUTED);

	DrawEditorRect(Sprites, pWhiteTexture, layout.Ruler, {0.065f, 0.078f, 0.095f, 1.0f});
	DrawEditorRect(Sprites, pWhiteTexture, layout.Chart, {0.045f, 0.055f, 0.07f, 1.0f});
	DrawEditorText(Text, TIMELINE_UTF8("TRACK"), 18.0f, layout.Ruler.Y + 8.0f, 0.46f, EDITOR_COLOR_MUTED);
	const float pixels_per_second = layout.Chart.Width / visible_time;
	const float major_step = pixels_per_second >= 600.0f ? 0.1f :
		(pixels_per_second >= 280.0f ? 0.2f : (pixels_per_second >= 140.0f ? 0.5f : 1.0f));
	const float minor_step = major_step * 0.2f;
	const float first_tick = std::floor(m_TimelineScrollSeconds / minor_step) * minor_step;
	for (float tick = first_tick; tick <= m_TimelineScrollSeconds + visible_time; tick += minor_step)
	{
		if (tick < 0.0f) { continue; }
		const float x = time_to_x(tick);
		const float quotient = tick / major_step;
		const bool major = std::abs(quotient - std::round(quotient)) < 0.025f;
		DrawEditorRect(Sprites, pWhiteTexture, {x, layout.Ruler.Y, 1.0f, layout.Chart.Y + layout.Chart.Height - layout.Ruler.Y},
			major ? DirectX::XMFLOAT4{0.19f, 0.23f, 0.27f, 0.65f} : DirectX::XMFLOAT4{0.11f, 0.14f, 0.17f, 0.45f});
		if (major && x >= layout.Chart.X - 2.0f && x <= layout.Chart.X + layout.Chart.Width - 46.0f) {
			DrawEditorText(Text, FormatTime(tick).c_str(), x + 4.0f, layout.Ruler.Y + 5.0f, 0.43f, EDITOR_COLOR_MUTED);
		}
	}

	const std::array<const char*, 5> track_names{
		TIMELINE_UTF8("アニメーション"), TIMELINE_UTF8("移動"), TIMELINE_UTF8("攻撃判定"),
		TIMELINE_UTF8("コンボ受付"), TIMELINE_UTF8("無敵時間")};
	const std::array<DirectX::XMFLOAT4, 5> track_colors{
		EDITOR_COLOR_BLUE, DirectX::XMFLOAT4{0.53f, 0.44f, 0.76f, 0.95f}, EDITOR_COLOR_GREEN,
		EDITOR_COLOR_AMBER, EDITOR_COLOR_CYAN};
	for (std::size_t row = 0; row < layout.TrackRows.size(); ++row)
	{
		const EditorRect track = layout.TrackRows[row];
		DrawEditorRect(Sprites, pWhiteTexture, track,
			(row % 2 == 0) ? DirectX::XMFLOAT4{0.065f, 0.078f, 0.095f, 1.0f} : DirectX::XMFLOAT4{0.055f, 0.068f, 0.084f, 1.0f});
		DrawEditorRect(Sprites, pWhiteTexture, {EDITOR_TRACK_LABEL_WIDTH - 1.0f, track.Y, 1.0f, track.Height}, EDITOR_COLOR_EDGE);
		DrawEditorText(Text, track_names[row], 18.0f, track.Y + 9.0f, 0.50f, track_colors[row]);
		DrawEditorRect(Sprites, pWhiteTexture, {layout.Chart.X, track.Y + track.Height - 1.0f, layout.Chart.Width, 1.0f},
			{0.16f, 0.19f, 0.22f, 0.6f});
	}

	const auto draw_interval = [&](std::size_t Row, float Start, float Finish,
		const DirectX::XMFLOAT4& Color, bool Selected, const char* Label)
	{
		if (Row >= layout.TrackRows.size() || Finish < m_TimelineScrollSeconds || Start > m_TimelineScrollSeconds + visible_time) { return; }
		const EditorRect track = layout.TrackRows[Row];
		const float x0 = std::clamp(time_to_x(Start), layout.Chart.X, layout.Chart.X + layout.Chart.Width);
		const float x1 = std::clamp(time_to_x(Finish), layout.Chart.X, layout.Chart.X + layout.Chart.Width);
		const float width = std::max(4.0f, x1 - x0);
		const EditorRect block{x0, track.Y + 6.0f, width, std::max(18.0f, track.Height - 12.0f)};
		DrawEditorRect(Sprites, pWhiteTexture, block, Selected ? DirectX::XMFLOAT4{Color.x, Color.y, Color.z, 1.0f} : Color);
		DrawEditorRect(Sprites, pWhiteTexture, {block.X, block.Y, block.Width, 1.0f}, {1.0f, 1.0f, 1.0f, 0.28f});
		DrawEditorRect(Sprites, pWhiteTexture, {block.X + block.Width - 3.0f, block.Y, 3.0f, block.Height}, {0.92f, 0.96f, 0.98f, 0.8f});
		if (Label && block.Width > 54.0f) { DrawEditorText(Text, Label, block.X + 6.0f, block.Y + 4.0f, 0.44f); }
		if (Selected) {
			DrawEditorRect(Sprites, pWhiteTexture, {block.X, block.Y, block.Width, 1.5f}, {1.0f, 0.94f, 0.65f, 1.0f});
			DrawEditorRect(Sprites, pWhiteTexture, {block.X, block.Y + block.Height - 1.5f, block.Width, 1.5f}, {1.0f, 0.94f, 0.65f, 1.0f});
		}
	};

	draw_interval(0, 0.0f, end, EDITOR_COLOR_BLUE, false, m_ClipName.c_str());
	const float movement_distance = PreviewDistance(end);
	draw_interval(1, 0.0f, end, {0.53f, 0.44f, 0.76f, 0.56f}, m_InspectorField == InspectorField::MovementDistance, nullptr);
	DrawEditorText(Text, (FormatTime(movement_distance) + " m").c_str(), layout.Chart.X + 8.0f, layout.TrackRows[1].Y + 10.0f, 0.43f);
	for (std::size_t i = 0; i < m_Data.Windows.size(); ++i)
	{
		char label[24]{};
		sprintf_s(label, "HIT %02d", static_cast<int>(i + 1));
		draw_interval(2, m_Data.Windows[i].Start, m_Data.Windows[i].Start + m_Data.Windows[i].Duration,
			EDITOR_COLOR_GREEN, static_cast<int>(i) == m_SelectedWindow, label);
	}
	draw_interval(3, m_Data.ComboStartTime, m_Data.ComboEndTime, EDITOR_COLOR_AMBER, false, "COMBO WINDOW");
	const float min_time_x = time_to_x(m_Data.MinComboTransTime);
	DrawEditorRect(Sprites, pWhiteTexture, {min_time_x - 1.0f, layout.TrackRows[3].Y + 3.0f, 2.0f, layout.TrackRows[3].Height - 6.0f}, EDITOR_COLOR_CYAN);
	if (IsDodge()) {
		draw_interval(4, m_Data.Tracks.InvincibleStart, m_Data.Tracks.InvincibleEnd, EDITOR_COLOR_CYAN,
			m_InspectorField == InspectorField::InvincibleStart || m_InspectorField == InspectorField::InvincibleEnd,
			"INVINCIBLE");
	}
	else {
		DrawEditorText(Text, TIMELINE_UTF8("このアクションに無敵区間はありません"), layout.Chart.X + 8.0f,
			layout.TrackRows[4].Y + 10.0f, 0.43f, EDITOR_COLOR_MUTED);
	}

	const float playhead_x = time_to_x(m_ScrubSeconds);
	if (playhead_x >= layout.Chart.X && playhead_x <= layout.Chart.X + layout.Chart.Width) {
		DrawEditorRect(Sprites, pWhiteTexture, {playhead_x - 1.0f, layout.Ruler.Y, 2.0f,
			layout.TrackRows.back().Y + layout.TrackRows.back().Height - layout.Ruler.Y}, EDITOR_COLOR_RED);
		DrawEditorRect(Sprites, pWhiteTexture, {playhead_x - 5.0f, layout.Ruler.Y, 10.0f, 8.0f}, EDITOR_COLOR_RED);
	}

	DrawEditorText(Text, TIMELINE_UTF8("Space 再生/停止   ← → 1フレーム   Ctrl+Z/Y 戻す/やり直す"),
		18.0f, screen_height - 18.0f, 0.44f, EDITOR_COLOR_MUTED);
	DrawEditorText(Text, TIMELINE_UTF8("ホイール 拡大   Shift+ホイール 横移動   吸着は1/30秒"),
		layout.Chart.X + 8.0f, layout.Timeline.Y + layout.Timeline.Height - 18.0f, 0.44f, EDITOR_COLOR_MUTED);

	if (m_PendingAction != PendingAction::None)
	{
		DrawEditorRect(Sprites, pWhiteTexture, {0.0f, 0.0f, screen_width, screen_height}, {0.015f, 0.02f, 0.03f, 0.78f});
		DrawEditorRect(Sprites, pWhiteTexture, layout.Dialog, EDITOR_COLOR_PANEL);
		DrawEditorRect(Sprites, pWhiteTexture, {layout.Dialog.X, layout.Dialog.Y, layout.Dialog.Width, 2.0f}, EDITOR_COLOR_CYAN);
		DrawEditorText(Text, TIMELINE_UTF8("未保存の変更があります"), layout.Dialog.X + 24.0f, layout.Dialog.Y + 26.0f, 0.72f);
		DrawEditorText(Text, TIMELINE_UTF8("変更を保存してから続けますか？"), layout.Dialog.X + 24.0f, layout.Dialog.Y + 72.0f, 0.56f, EDITOR_COLOR_MUTED);
		DrawEditorButton(Sprites, Text, pWhiteTexture, layout.DialogSaveButton, TIMELINE_UTF8("保存して続行"), cursor, true);
		DrawEditorButton(Sprites, Text, pWhiteTexture, layout.DialogDiscardButton, TIMELINE_UTF8("破棄して続行"), cursor, false);
		DrawEditorButton(Sprites, Text, pWhiteTexture, layout.DialogCancelButton, TIMELINE_UTF8("キャンセル"), cursor, false);
	}
}

// ワールド移動と現在の判定位置をモデルに重ねる.
void ActionTimelineEditor::DrawPreviewOverlay(const MmdlActor& Actor) const
{
#if _DEBUG
	if (!m_IsPlayerModel || !m_IsPreviewing || !IsExtendedState()) { return; }
	auto* p_renderer = ServiceLocator::Get<DebugColliderRenderer>();
	if (!p_renderer) { return; }
	const float x = PreviewDistance(m_ScrubSeconds);
	const float end = IsDodge() ? m_Data.Tracks.Duration : m_Data.ComboEndTime;
	p_renderer->RegisterLine({0.0f, 0.02f, 0.0f}, {PreviewDistance(end), 0.02f, 0.0f}, {0.9f, 0.75f, 0.15f});
	if (IsDodge())
	{
		const bool invincible = ActionTimelineSettings::IsInvincible(m_Data.Tracks, m_ScrubSeconds);
		p_renderer->RegisterCapsule({x, 0.5f, 0.0f}, {x, 1.5f, 0.0f}, 0.5f,
			invincible ? DirectX::XMFLOAT3{0.5f, 0.5f, 0.5f} : DirectX::XMFLOAT3{0.1f, 0.4f, 1.0f});
	}
	else
	{
		const bool active = std::any_of(m_Data.Windows.begin(), m_Data.Windows.end(), [this](const WindowParam& window) {
			return m_ScrubSeconds >= window.Start && m_ScrubSeconds < window.Start + window.Duration;
		});
		const auto world = DirectX::XMMatrixScaling(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE) *
			DirectX::XMMatrixRotationY(DirectX::XM_PIDIV2) * DirectX::XMMatrixTranslation(x, 0.0f, 0.0f);
		const auto draw_weapon = [&](const char* Bone, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End, float Radius) {
			struct Segment { DirectX::XMFLOAT3 Start, End; float Radius; };
			Segment segment{{}, {}, Radius * PLAYER_SCALE};
			if (!Actor.TryGetBoneModelSegment(Bone, Start, End, segment.Start, segment.End)) { return; }
			ActionTimelineSettings::AdjustSword(segment, m_Data.SwordRadiusScale, m_Data.SwordShift);
			for (auto* p_point : {&segment.Start, &segment.End}) {
				DirectX::XMStoreFloat3(p_point, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(p_point), world));
			}
			p_renderer->RegisterCapsule(segment.Start, segment.End, segment.Radius,
				active ? DirectX::XMFLOAT3{1.0f, 0.2f, 0.1f} : DirectX::XMFLOAT3{0.45f, 0.45f, 0.45f});
		};
		draw_weapon("player_Hand_R", ActionTimelineSettings::PLAYER_RIGHT_START,
			ActionTimelineSettings::PLAYER_RIGHT_END, ActionTimelineSettings::PLAYER_RIGHT_RADIUS);
		draw_weapon("player_Hand_L", ActionTimelineSettings::PLAYER_LEFT_START,
			ActionTimelineSettings::PLAYER_LEFT_END, ActionTimelineSettings::PLAYER_LEFT_RADIUS);
	}
	p_renderer->Draw();
#else
	(void)Actor;
#endif
}

// 編集データを差し替える.
void ActionTimelineEditor::ApplySettings(const SettingsData& Data)
{
	// 自身への反映は不要.
	if (&Data == &m_Data) { return; }

	// 反映前にコピーを用意する.
	SettingsData copied{ Data };
	m_Data = std::move(copied);
	m_ClipName = m_Data.Tracks.Clip;
}

// 保存済みの値から変更されているか確認する.
bool ActionTimelineEditor::IsDirty() const
{
	return !SettingsEquals(m_Data, m_SavedData) || m_ClipName != m_SavedClipName;
}

// アクションのファイル一覧を更新する.
bool ActionTimelineEditor::ScanFiles()
{
	std::vector<std::string> files{};
	std::error_code error{};
	std::filesystem::directory_iterator it{ JSON_DIR, error };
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
	for (const auto& state : STATE_TRACKS) {
		if (state.IsDodge) { files.emplace_back(state.Selection); }
	}
	m_FileNames = std::move(files);
	return true;
}

// 選択中のファイルを読み込む.
bool ActionTimelineEditor::LoadSelected(MmdlActor* pActor)
{
	if (m_SelectedFile.empty()) { return false; }
	const std::filesystem::path path = IsDodge() ? std::filesystem::path(ActionTimelineSettings::DODGE_FILE) :
		std::filesystem::path(JSON_DIR) / m_SelectedFile;
	const nlohmann::json data = ActionTimelineSettings::Read(path);
	if (!IsDodge() && !data.is_object()) { return false; }

	SettingsData loaded{};
	try {
		if (IsDodge()) {
			loaded.Tracks = ActionTimelineSettings::ReadDodge(data);
			loaded.ComboEndTime = loaded.Tracks.Duration;
		}
		else {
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
			const auto& tuning = CombatTuning::Get();
			using ActionTimelineSettings::Number;
			loaded.Tracks.Clip = data.value("AnimationClip", std::string{FindClipName()});
			loaded.Tracks.Speed = Number(data, "AnimationSpeed", 1.0f, 0.01f, 60.0f);
			loaded.Tracks.Blend = Number(data, "EntryBlend", 0.2f, 0.001f, 0.2f);
			loaded.Tracks.Distance = Number(data, "RushDistance", tuning.ComboRushDistance, 0.0f, 100.0f);
			loaded.Tracks.RushPhase = Number(data, "RushPhase", tuning.ComboRushPhaseRatio, 0.1f, 1.0f);
			loaded.OverrideMotion = data.contains("RushDistance") || data.contains("RushPhase");
			loaded.OverrideBlend = data.contains("EntryBlend");
			loaded.SwordRadiusScale = Number(data, "SwordRadiusScale", 1.0f, 0.1f, 4.0f);
			loaded.SwordShift = Number(data, "SwordShift", 0.0f, -1.0f, 1.0f);
		}
	}
	catch (const nlohmann::json::exception&) { return false; }

	// 正しく読み込めた場合だけ編集中の設定を切り替える.
	if (pActor && m_IsPreviewing && m_IsPlayerModel) {
		pActor->SetWorldMatrix(DirectX::XMMatrixScaling(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE) *
			DirectX::XMMatrixRotationY(DirectX::XM_PIDIV2));
	}
	m_SelectedPath   = path;
	m_Data           = std::move(loaded);
	m_SelectedWindow = -1;
	m_InspectorScrollRows = 0;
	m_InspectorField = IsDodge() ? InspectorField::InvincibleStart : InspectorField::ComboStart;
	m_ScrubSeconds   = 0.0f;
	m_DragMode       = DragMode::None;
	m_DragWindow     = -1;
	m_ClipName       = m_Data.Tracks.Clip;
	m_SavedData      = m_Data;
	m_SavedClipName  = m_ClipName;
	m_IsPreviewing   = false;
	m_IsPlaying      = false;
	m_IsClipReviewRequired = false;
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
	if (IsDodge())
	{
		const auto& tracks = m_Data.Tracks;
		auto out = ActionTimelineSettings::Read(m_SelectedPath);
		if (!out.is_object()) { out = nlohmann::json::object(); }
		out.update(nlohmann::json{{"AnimationClip", m_ClipName}, {"AnimationSpeed", tracks.Speed}, {"EntryBlend", tracks.Blend},
			{"Distance", tracks.Distance}, {"Duration", tracks.Duration}, {"InvincibleStart", tracks.InvincibleStart},
			{"InvincibleEnd", tracks.InvincibleEnd}, {"UseDodgeCurve", tracks.UseDodgeCurve}});
		const bool saved = FileManager::JsonSave(m_SelectedPath, out);
		if (saved) {
			m_SavedData = m_Data;
			m_SavedClipName = m_ClipName;
		}
		return saved;
	}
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
	if (IsExtendedState())
	{
		out["AnimationClip"] = m_ClipName;
		out["AnimationSpeed"] = saved.Tracks.Speed;
		if (saved.OverrideBlend) { out["EntryBlend"] = saved.Tracks.Blend; }
		else { out.erase("EntryBlend"); }
		if (saved.OverrideMotion) {
			out["RushDistance"] = saved.Tracks.Distance;
			out["RushPhase"] = saved.Tracks.RushPhase;
		}
		else { out.erase("RushDistance"); out.erase("RushPhase"); }
		out["SwordRadiusScale"] = saved.SwordRadiusScale;
		out["SwordShift"] = saved.SwordShift;
	}

	if (!FileManager::JsonSave(m_SelectedPath, out)) { return false; }
	m_Data = std::move(saved);
	m_SavedData = m_Data;
	m_SavedClipName = m_ClipName;
	return true;
}

// 対応するクリップ名を取得する.
const char* ActionTimelineEditor::FindClipName() const
{
	for (const ClipMapping& mapping : CLIP_MAPPINGS)
	{
		if (m_SelectedFile == mapping.FileName) { return mapping.ClipName; }
	}
	return "";
}

// 再生位置を反映する.
void ActionTimelineEditor::ApplyScrub(MmdlActor& Actor)
{
	if (IsExtendedState())
	{
		if (!m_IsPlayerModel) { return; }
		const auto& clips = Actor.GetClips();
		const auto it = std::find_if(clips.begin(), clips.end(),
			[this](const auto& clip) { return clip.Name == m_ClipName; });
		if (it == clips.end()) { return; }
		if (Actor.GetCurrentClipIndex() != static_cast<int>(it - clips.begin())) {
			Actor.PlayAnimation(m_ClipName);
			Actor.ClearAnimationCrossFade();
		}
		Actor.SetAnimationLooping(false);
		const float clip_seconds = std::min(m_ScrubSeconds * m_Data.Tracks.Speed, Actor.GetCurrentAnimationDurationSeconds());
		Actor.SetCurrentFrame(clip_seconds * 30.0f);
		const float distance = PreviewDistance(m_ScrubSeconds);
		Actor.SetWorldMatrix(DirectX::XMMatrixScaling(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE) *
			DirectX::XMMatrixRotationY(DirectX::XM_PIDIV2) * DirectX::XMMatrixTranslation(distance, 0.0f, 0.0f));
		m_IsPreviewing = true;
		return;
	}
	if (!m_ClipName.empty() && Actor.GetCurrentClipIndex() < 0)
	{
		// 未再生状態ではSetCurrentFrameが無視されるため、まずクリップを起動する.
		Actor.PlayAnimation(m_ClipName);
	}
	Actor.SetCurrentFrame(m_ScrubSeconds * 30.0f);
}

// 選択中のステートに対応したトラックを表示する.
void ActionTimelineEditor::DrawStateTracks(MmdlActor& Actor)
{
	auto& tracks = m_Data.Tracks;
	if (ImGui::BeginCombo(IMGUI_JP("クリップ"), m_ClipName.c_str()))
	{
		for (const auto& clip : Actor.GetClips()) {
			if (ImGui::Selectable(clip.Name.c_str(), clip.Name == m_ClipName) && clip.Name != m_ClipName) {
				m_ClipName = clip.Name;
				tracks.Clip = m_ClipName;
				m_IsClipReviewRequired = true;
			}
		}
		ImGui::EndCombo();
	}
	ImGui::SliderFloat(IMGUI_JP("基準再生倍率"), &tracks.Speed, 0.01f, 60.0f, "%.2f",
		ImGuiSliderFlags_AlwaysClamp);
	if (!IsDodge()) { ImGui::Checkbox(IMGUI_JP("切り替え時間を上書き"), &m_Data.OverrideBlend); }
	if (IsDodge() || m_Data.OverrideBlend) {
		ImGui::SliderFloat(IMGUI_JP("切り替え（秒）"), &tracks.Blend, 0.001f, 0.2f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
	}
	if (!IsDodge()) { ImGui::Checkbox(IMGUI_JP("踏み込みを個別設定"), &m_Data.OverrideMotion); }
	if (IsDodge() || m_Data.OverrideMotion) {
		ImGui::SliderFloat(IMGUI_JP("本体移動距離（0で移動なし）"), &tracks.Distance, 0.0f, 25.0f,
			"%.2f", ImGuiSliderFlags_AlwaysClamp);
	}
	if (IsDodge())
	{
		const float old_duration = tracks.Duration;
		ImGui::SliderFloat(IMGUI_JP("回避時間（秒）"), &tracks.Duration, 0.05f, 5.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
		if (old_duration != tracks.Duration) {
			tracks.InvincibleStart = std::min(tracks.InvincibleStart, tracks.Duration);
			tracks.InvincibleEnd = std::min(tracks.InvincibleEnd, tracks.Duration);
		}
		ImGui::Checkbox(IMGUI_JP("既存の回避曲線（オフで等速）"), &tracks.UseDodgeCurve);
		ImGui::SliderFloat(IMGUI_JP("無敵開始（秒）"), &tracks.InvincibleStart, 0.0f, tracks.Duration,
			"%.3f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SliderFloat(IMGUI_JP("無敵終了（秒）"), &tracks.InvincibleEnd, tracks.InvincibleStart, tracks.Duration,
			"%.3f", ImGuiSliderFlags_AlwaysClamp);
		tracks.InvincibleEnd = std::max(tracks.InvincibleStart, tracks.InvincibleEnd);
	}
	else
	{
		if (m_Data.OverrideMotion) {
			ImGui::SliderFloat(IMGUI_JP("踏み込み区間の割合"), &tracks.RushPhase, 0.1f, 1.0f,
				"%.2f", ImGuiSliderFlags_AlwaysClamp);
		}
		ImGui::SliderFloat(IMGUI_JP("剣判定の半径倍率"), &m_Data.SwordRadiusScale, 0.1f, 4.0f,
			"%.2f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SliderFloat(IMGUI_JP("剣に沿う判定位置"), &m_Data.SwordShift, -1.0f, 1.0f,
			"%.2f", ImGuiSliderFlags_AlwaysClamp);
	}
	if (m_IsClipReviewRequired) {
		ImGuiManager::Text("クリップ変更後も判定時刻はそのままです。保存前に確認してください.");
	}

	const float end = IsDodge() ? tracks.Duration : m_Data.ComboEndTime;
	if (ImGui::Button(m_IsPlaying ? IMGUI_JP("一時停止") : IMGUI_JP("先頭から再生"))) {
		m_IsPlaying = !m_IsPlaying;
		if (m_IsPlaying) {
			m_ScrubSeconds = 0.0f;
			Actor.PlayAnimation("dual_sword_ue_idle_fk_v1");
			Actor.ClearAnimationCrossFade();
			Actor.SetCurrentFrame(0.0f);
			Actor.Update();
			const float blend = IsDodge() || m_Data.OverrideBlend ? tracks.Blend : 0.2f;
			Actor.SetNextAnimationBlendDuration(blend);
			Actor.PlayAnimation(m_ClipName);
		}
	}
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("前のフレーム"))) { m_IsPlaying = false; m_ScrubSeconds -= 1.0f / 60.0f; m_IsPreviewing = true; }
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("次のフレーム"))) { m_IsPlaying = false; m_ScrubSeconds += 1.0f / 60.0f; m_IsPreviewing = true; }
	if (ImGui::SliderFloat(IMGUI_JP("時間（秒）"), &m_ScrubSeconds, 0.0f, end,
		"%.3f", ImGuiSliderFlags_AlwaysClamp)) {
		m_IsPlaying = false;
		Actor.ClearAnimationCrossFade();
		m_IsPreviewing = true;
	}
	if (m_IsPlaying) {
		const float delta = GameTime::GetDeltaTime();
		if (std::isfinite(delta) && delta > 0.0f) { m_ScrubSeconds += delta; }
		m_IsPreviewing = true;
		if (m_ScrubSeconds >= end) { m_IsPlaying = false; }
	}
	m_ScrubSeconds = std::clamp(m_ScrubSeconds, 0.0f, end);
	if (m_IsPreviewing) { ApplyScrub(Actor); }
	if (IsDodge()) {
		const ImVec2 origin = ImGui::GetCursorScreenPos();
		const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
		ImGui::InvisibleButton("##dodge-invincibility", ImVec2(width, 16.0f));
		if (ImGui::IsItemActive() && ImGui::IsMouseDown(0)) {
			m_IsPlaying = false;
			m_IsPreviewing = true;
			m_ScrubSeconds = tracks.Duration * std::clamp((ImGui::GetIO().MousePos.x - origin.x) / width, 0.0f, 1.0f);
			Actor.ClearAnimationCrossFade();
			ApplyScrub(Actor);
		}
		ImDrawList* draw = ImGui::GetWindowDrawList();
		const auto x = [&](float time) { return origin.x + width * time / tracks.Duration; };
		draw->AddRectFilled(origin, {origin.x + width, origin.y + 16.0f}, IM_COL32(45, 55, 75, 255));
		draw->AddRectFilled({x(tracks.InvincibleStart), origin.y}, {x(tracks.InvincibleEnd), origin.y + 16.0f},
			IM_COL32(45, 140, 130, 255));
		draw->AddLine({x(m_ScrubSeconds), origin.y}, {x(m_ScrubSeconds), origin.y + 16.0f}, IM_COL32_WHITE, 2.0f);
		ImGui::TextUnformatted(ActionTimelineSettings::IsInvincible(tracks, m_ScrubSeconds)
			? IMGUI_JP("無敵") : IMGUI_JP("被弾可能"));
	}
	ImGui::Text(IMGUI_JP("本体移動: %.2f（障害物なし）"), static_cast<double>(PreviewDistance(m_ScrubSeconds)));
	if (!IsDodge() && !m_Data.OverrideMotion) {
		ImGuiManager::Text("既定の攻撃はボスまでの距離で踏み込みます。表示は戦闘設定の距離を使った参考値です.");
	}
}

// 通常回避を選択中か.
bool ActionTimelineEditor::IsDodge() const noexcept
{
	for (const auto& state : STATE_TRACKS) {
		if (m_SelectedFile == state.Selection) { return state.IsDodge; }
	}
	return false;
}

// ステート編集に対応するアクションか.
bool ActionTimelineEditor::IsExtendedState() const noexcept
{
	for (const auto& state : STATE_TRACKS) {
		if (m_SelectedFile == state.Selection) { return true; }
	}
	return false;
}

// プレビュー原点からの水平移動距離を算出.
float ActionTimelineEditor::PreviewDistance(float Seconds) const noexcept
{
	if (IsDodge()) { return ActionTimelineSettings::DodgeDistanceAt(m_Data.Tracks, Seconds); }
	const auto& tuning = CombatTuning::Get();
	const float distance = m_Data.OverrideMotion ? m_Data.Tracks.Distance : tuning.ComboRushDistance;
	const float phase = m_Data.OverrideMotion ? m_Data.Tracks.RushPhase : tuning.ComboRushPhaseRatio;
	return distance * ActionTimelineSettings::AttackRushRatio(Seconds, m_Data.ComboEndTime, phase);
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

	ImGui::InvisibleButton("##timeline", ImVec2(width, BAR_HEIGHT));
	const bool is_hovered = ImGui::IsItemHovered();
	ImGuiIO& io = ImGui::GetIO();

	// バー背景.
	draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + BAR_HEIGHT), IM_COL32(38, 38, 38, 255), 3.0f);

	// 0.1秒刻みのグリッドと秒ラベル.
	for (float tick = 0.0f; tick <= time_max; tick += 0.1f)
	{
		const float x = time_to_x(tick);
		draw->AddLine(ImVec2(x, origin.y + BAR_HEIGHT - 6.0f), ImVec2(x, origin.y + BAR_HEIGHT), IM_COL32(90, 90, 90, 255));
		if (static_cast<int>(tick * 10.0f + 0.5f) % 5 == 0)
		{
			char text[16] = {};
			snprintf(text, sizeof(text), "%.1fs", tick);
			draw->AddText(ImVec2(x + 2.0f, origin.y + BAR_HEIGHT - 14.0f), IM_COL32(150, 150, 150, 255), text);
		}
	}

	// ComboStartTime/MinComboTransTimeのマーカー(上から下への縦線).
	const auto draw_marker = [&](float time, ImU32 color) {
		const float x = time_to_x(time);
		draw->AddLine(ImVec2(x, origin.y), ImVec2(x, origin.y + BAR_HEIGHT), color, 2.0f);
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

		draw->AddRectFilled(ImVec2(x0, origin.y), ImVec2(x1, origin.y + BAR_HEIGHT),
			is_selected ? IM_COL32(110, 230, 140, 130) : IM_COL32(80, 190, 120, 80));
		draw->AddRect(ImVec2(x0, origin.y), ImVec2(x1, origin.y + BAR_HEIGHT),
			is_selected ? IM_COL32(240, 240, 160, 255) : IM_COL32(80, 190, 120, 255));

		// 右端ハンドル(Duration変更のつまみ).
		draw->AddRectFilled(ImVec2(x1 - 3.0f, origin.y), ImVec2(x1 + 3.0f, origin.y + BAR_HEIGHT), IM_COL32(220, 220, 220, 200));
	}

	// 再生位置カーソル(MmdlActorの実際の再生位置に追従する).
	{
		const float current = Actor.GetCurrentAnimationSeconds();
		const float x = time_to_x(current);
		draw->AddLine(ImVec2(x, origin.y), ImVec2(x, origin.y + BAR_HEIGHT), IM_COL32(255, 110, 70, 255), 2.0f);
	}
	draw->AddRect(ImVec2(origin.x, origin.y), ImVec2(origin.x + width, origin.y + BAR_HEIGHT), IM_COL32(120, 120, 120, 255));

	{
		ImGui::Text(IMGUI_JP("確認時刻: %.2f秒"), static_cast<double>(m_ScrubSeconds));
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
			if (std::abs(io.MousePos.x - time_to_x(window.Start + window.Duration)) <= HANDLE_GRAB_PX)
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
			if (std::abs(io.MousePos.x - time_to_x(m_Data.ComboStartTime)) <= HANDLE_GRAB_PX)
			{
				m_DragMode = DragMode::MoveComboStart;
			}
			else if (std::abs(io.MousePos.x - time_to_x(m_Data.MinComboTransTime)) <= HANDLE_GRAB_PX)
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
			if (IsExtendedState()) {
				m_IsPlaying = false;
				m_ScrubSeconds = std::min(m_ScrubSeconds, m_Data.ComboEndTime);
				Actor.ClearAnimationCrossFade();
			}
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
	case DragMode::ResizeWindowStart: p_label = "区間開始変更"; break;
	case DragMode::ResizeWindow:  p_label = "区間長変更"; break;
	case DragMode::MoveComboStart: p_label = "コンボ受付開始移動"; break;
	case DragMode::MoveComboEnd: p_label = "アクション終了変更"; break;
	case DragMode::MoveMinTrans:   p_label = "最低遷移時刻移動"; break;
	case DragMode::MoveInvincibilityStart: p_label = "無敵開始変更"; break;
	case DragMode::MoveInvincibilityEnd: p_label = "無敵終了変更"; break;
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
	return std::max(latest * TIMELINE_PAD_RATE, 0.1f);
}
