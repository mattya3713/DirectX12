#include "ActionTimelineEditor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <memory>
#include <sstream>
#include <system_error>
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
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/50_Input/Input.h"
#include "20_Resource/Font/FontLoader.h"
#include "20_Resource/Font/FontRegistry.h"
#include "99_Utility/FileManager/FileManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	static_assert(std::is_nothrow_move_assignable_v<ActionTimelineEditor::SettingsData>);

	constexpr float TIMELINE_PAD_RATE        = 1.05f; // 最長時刻に対する表示余白の割合.
	constexpr float PLAYER_SCALE             = 1.36f;
	constexpr float PREVIEW_TARGET_X         = 2.1f;
	constexpr float PREVIEW_TARGET_Y         = 1.25f;
	constexpr float PREVIEW_DISTANCE         = 6.835934f; // 基準カメラから注視点までの距離.
	constexpr float PREVIEW_PITCH            = 0.10258f;
	constexpr float PREVIEW_ROTATION_RATE    = 0.006f; // マウス1pxあたりの回転角(rad).
	constexpr float PREVIEW_PAN_RATE         = 0.0013f;
	constexpr float PREVIEW_WHEEL_RATE       = 0.15f;
	constexpr float PREVIEW_DODGE_SHIFT_X    = 1.75f;
	constexpr float PREVIEW_DODGE_OFFSET_Y   = -0.5f;
	constexpr float EDITOR_HEADER_HEIGHT     = 54.0f;
	constexpr float EDITOR_TRACK_LABEL_WIDTH = 224.0f;
	constexpr float EDITOR_FRAME_SECONDS     = 1.0f / 30.0f;
	constexpr float EDITOR_HANDLE_WIDTH      = 8.0f;
	constexpr float DRAG_START_THRESHOLD_PX  = 2.0f;
	constexpr int   EDITOR_FONT_HEIGHT      = 16; // ステートエディターの本文サイズ(px).
	constexpr char  EDITOR_FONT_ID[]        = "state_editor";

	#define TIMELINE_UTF8(Text) reinterpret_cast<const char*>(u8##Text)

	const char* AsUtf8(const char8_t* Utf8Text) noexcept
	{
		return Utf8Text ? reinterpret_cast<const char*>(Utf8Text) : "";
	}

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
		std::size_t TrackCount;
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
		EditorRect BackButton;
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

	EditorLayout MakeEditorLayout(float ScreenWidth, float ScreenHeight, std::size_t ActiveTrackCount)
	{
		const std::size_t track_count = std::clamp<std::size_t>(ActiveTrackCount, 1, 5);
		const float sidebar_width = std::clamp(ScreenWidth * 0.17f, 200.0f, 256.0f);
		const float inspector_width = std::clamp(ScreenWidth * 0.24f, 296.0f, 368.0f);
		const float timeline_height = std::clamp(ScreenHeight * 0.35f, 240.0f, 330.0f);
		const float timeline_y = (std::max)(EDITOR_HEADER_HEIGHT + 160.0f, ScreenHeight - timeline_height);
		const float tracks_avail = (std::max)(112.0f, ScreenHeight - timeline_y - 98.0f);
		const float row_height = std::clamp(tracks_avail / static_cast<float>(track_count), 28.0f, 46.0f);
		const float chart_x = EDITOR_TRACK_LABEL_WIDTH;
		const float chart_width = (std::max)(120.0f, ScreenWidth - chart_x - 18.0f);
		const float toolbar_y = timeline_y + 5.0f;
		const float ruler_y = timeline_y + 43.0f;
		const float tracks_y = timeline_y + 73.0f;

		EditorLayout layout{
			ScreenWidth, ScreenHeight, timeline_y, ScreenHeight - timeline_y,
			sidebar_width, inspector_width, row_height, track_count,
			{0.0f, 0.0f, ScreenWidth, EDITOR_HEADER_HEIGHT},
			{0.0f, EDITOR_HEADER_HEIGHT, sidebar_width, timeline_y - EDITOR_HEADER_HEIGHT},
			{sidebar_width, EDITOR_HEADER_HEIGHT, (std::max)(0.0f, ScreenWidth - sidebar_width - inspector_width), timeline_y - EDITOR_HEADER_HEIGHT},
			{sidebar_width + 64.0f, EDITOR_HEADER_HEIGHT + 5.0f, 26.0f, 24.0f},
			{sidebar_width + 300.0f, EDITOR_HEADER_HEIGHT + 5.0f, 26.0f, 24.0f},
			{ScreenWidth - inspector_width, EDITOR_HEADER_HEIGHT, inspector_width, timeline_y - EDITOR_HEADER_HEIGHT},
			{0.0f, timeline_y, ScreenWidth, ScreenHeight - timeline_y},
			{0.0f, toolbar_y, ScreenWidth, 36.0f},
			{chart_x, ruler_y, chart_width, 30.0f},
			{chart_x, tracks_y, chart_width, row_height * static_cast<float>(track_count)},
			{},
			{ScreenWidth - 388.0f, 10.0f, 64.0f, 34.0f},
			{ScreenWidth - 318.0f, 10.0f, 84.0f, 34.0f},
			{ScreenWidth - 180.0f, 10.0f, 78.0f, 34.0f},
			{ScreenWidth - 96.0f, 10.0f, 82.0f, 34.0f},
			{12.0f, timeline_y - 34.0f, sidebar_width - 24.0f, 26.0f},
			{16.0f, toolbar_y + 2.0f, 34.0f, 30.0f},
			{54.0f, toolbar_y + 2.0f, 72.0f, 30.0f},
			{130.0f, toolbar_y + 2.0f, 34.0f, 30.0f},
			{176.0f, toolbar_y + 2.0f, 102.0f, 30.0f},
			{284.0f, toolbar_y + 2.0f, 98.0f, 30.0f},
			{392.0f, toolbar_y + 2.0f, 88.0f, 30.0f},
			{488.0f, toolbar_y + 2.0f, 36.0f, 30.0f},
			{528.0f, toolbar_y + 2.0f, 36.0f, 30.0f},
			{568.0f, toolbar_y + 2.0f, 72.0f, 30.0f},
			{ScreenWidth * 0.5f - 228.0f, ScreenHeight * 0.5f - 112.0f, 456.0f, 224.0f},
			{ScreenWidth * 0.5f - 208.0f, ScreenHeight * 0.5f + 48.0f, 132.0f, 38.0f},
			{ScreenWidth * 0.5f - 66.0f, ScreenHeight * 0.5f + 48.0f, 132.0f, 38.0f},
			{ScreenWidth * 0.5f + 76.0f, ScreenHeight * 0.5f + 48.0f, 132.0f, 38.0f},
		};
		for (std::size_t i = 0; i < track_count; ++i) {
			layout.TrackRows[i] = {0.0f, tracks_y + static_cast<float>(i) * row_height,
				ScreenWidth, row_height};
		}
		return layout;
	}

	bool Contains(const EditorRect& Rect, float X, float Y) noexcept
	{
		return X >= Rect.X && X <= Rect.X + Rect.Width && Y >= Rect.Y && Y <= Rect.Y + Rect.Height;
	}

	const DirectX::XMFLOAT4 EDITOR_COLOR_BG       { 0.098f, 0.102f, 0.110f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_PANEL    { 0.125f, 0.129f, 0.137f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_CONTROL  { 0.172f, 0.178f, 0.190f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_HOVER    { 0.231f, 0.239f, 0.255f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_SELECTED { 0.180f, 0.271f, 0.357f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_EDGE     { 0.196f, 0.204f, 0.216f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_TEXT     { 0.913f, 0.921f, 0.933f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_MUTED    { 0.651f, 0.675f, 0.710f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_DISABLED { 0.505f, 0.525f, 0.556f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_CYAN     { 0.460f, 0.672f, 0.804f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_BLUE     { 0.352f, 0.502f, 0.663f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_GREEN    { 0.373f, 0.643f, 0.542f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_AMBER    { 0.824f, 0.696f, 0.488f, 1.0f };
	const DirectX::XMFLOAT4 EDITOR_COLOR_RED      { 0.953f, 0.471f, 0.443f, 1.0f };

	void DrawEditorRect(SpriteRenderer& Sprites, ID3D12Resource* pWhite,
		const EditorRect& Rect, const DirectX::XMFLOAT4& Color)
	{
		if (Rect.Width <= 0.0f || Rect.Height <= 0.0f) { return; }
		Sprites.DrawSprite2D(pWhite, Rect.X, Rect.Y, Rect.Width, Rect.Height, Color);
	}


	EditorRect StateButtonRect(const EditorLayout& Layout, std::size_t Index) noexcept
	{
		return {12.0f, 84.0f + static_cast<float>(Index) * 37.0f, Layout.SidebarWidth - 24.0f, 33.0f};
	}

	EditorRect InspectorRowRect(const EditorLayout& Layout, std::size_t Index) noexcept
	{
		return {Layout.Inspector.X + 12.0f, Layout.Inspector.Y + 86.0f + static_cast<float>(Index) * 46.0f,
			Layout.Inspector.Width - 24.0f, 40.0f};
	}

	EditorRect InspectorMinusRect(const EditorRect& Row) noexcept
	{
		return {Row.X + Row.Width - 68.0f, Row.Y + 5.0f, 28.0f, Row.Height - 10.0f};
	}

	EditorRect InspectorPlusRect(const EditorRect& Row) noexcept
	{
		return {Row.X + Row.Width - 34.0f, Row.Y + 5.0f, 28.0f, Row.Height - 10.0f};
	}

	EditorRect InspectorToggleRect(const EditorRect& Row) noexcept
	{
		return {Row.X + Row.Width - 68.0f, Row.Y + 5.0f, 62.0f, Row.Height - 10.0f};
	}

	float SnapTime(float Seconds, bool IsEnabled) noexcept
	{
		if (!IsEnabled) { return Seconds; }
		return std::round(Seconds / EDITOR_FRAME_SECONDS) * EDITOR_FRAME_SECONDS;
	}

	std::string FormatFloat(float Value, int Precision)
	{
		std::ostringstream stream{};
		stream << std::fixed << std::setprecision(Precision) << Value;
		return stream.str();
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
			A.Sword == B.Sword &&
			A.OverrideMotion == B.OverrideMotion &&
			A.OverrideBlend == B.OverrideBlend;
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
		ActionTimelineEditor* const m_pOwner;                // 編集対象.
		const ActionTimelineEditor::SettingsData m_OldState; // 編集前.
		const ActionTimelineEditor::SettingsData m_NewState; // 編集後.
		const char* const m_Label;                           // 操作名.
	};
}

// 初期化.
ActionTimelineEditor::ActionTimelineEditor()
	: m_FileNames               {}
	, m_SelectedState           { PlayerState::eID::AttackCombo_0 }
	, m_SelectedFile            {}
	, m_SelectedPath            {}
	, m_Data                    {}
	, m_SavedData               {}
	, m_ClipName                {}
	, m_SavedClipName           {}
	, m_SelectedWindow          { -1 }
	, m_ScrubSeconds            { 0.0f }
	, m_DragMode                { DragMode::None }
	, m_DragMoved               { false }
	, m_DragStartCursorX        { 0.0f }
	, m_DragWindow              { -1 }
	, m_DragGrabOffset          { 0.0f }
	, m_DragStartSnapshot       {}
	, m_IsSaveFailed            { false }
	, m_IsLoadFailed            { false }
	, m_IsPreviewing            { false }
	, m_IsClipReviewRequired    { false }
	, m_IsPlayerModel           { false }
	, m_IsPlaying               { false }
	, m_IsStandaloneInitialized { false }
	, m_IsSnapEnabled           { false }
	, m_TimelineZoom            { 1.0f }
	, m_TimelineScrollSeconds   { 0.0f }
	, m_InspectorScrollRows     { 0 }
	, m_InspectorField          { InspectorField::PlaybackSpeed }
	, m_PendingAction           { PendingAction::None }
	, m_PendingStateSelection   { PlayerState::eID::None }
	, m_Commands                {}
#if _DEBUG
	, m_IsClipAuthoring         { false }
#endif
	, m_PreviewGesture          { PreviewGesture::None }
	, m_IsPreviewCameraAdjusted { false }
	, m_PreviewCameraTarget     {}
	, m_PreviewCameraDistance   { PREVIEW_DISTANCE }
	, m_PreviewCameraYaw        { 0.0f }
	, m_PreviewCameraPitch      { PREVIEW_PITCH }
{
	m_IsLoadFailed = !ScanFiles();

	// 初回は通常攻撃1段目を選択して読み込んでおく(アクターは未確定なのでクリップ再生はしない).
	if (!m_FileNames.empty())
	{
		m_SelectedState = PlayerState::eID::AttackCombo_0;
		m_SelectedFile  = ActionTimelineSettings::ATTACK_0_FILE;
		if (!LoadSelected(nullptr)) { m_IsLoadFailed = true; m_SelectedFile.clear(); }
	}
}

// 編集画面を描画する.
void ActionTimelineEditor::Draw(MmdlActor& Actor, bool IsPlayerModel)
{
	m_IsPlayerModel = IsPlayerModel;
	ImGui::SetNextWindowPos(ImVec2(500.0f, 430.0f), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin(IMGUI_JP("ステートエディター###Action Timeline Editor"))) { ImGui::End(); return; }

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

	const bool clip_missing = IsExtendedState() && (!IsPlayerModel ||
		std::none_of(Actor.GetClips().begin(), Actor.GetClips().end(),
			[this](const auto& clip) { return clip.Name == m_ClipName; }));
	ImGui::BeginDisabled(m_IsLoadFailed || m_SelectedPath.empty() || clip_missing);
	if (ImGui::Button(IMGUI_JP("保存")))
	{
		m_IsSaveFailed = !SaveSelected();
		if (!m_IsSaveFailed) { m_IsClipReviewRequired = false; }
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("再読込")))
	{
		ReloadCurrent(&Actor);
	}
	ImGui::SameLine();
	ImGui::TextColored(IsDirty() ? ImVec4(0.95f, 0.72f, 0.22f, 1.0f) : ImVec4(0.55f, 0.65f, 0.72f, 1.0f),
		IsDirty() ? IMGUI_JP("● 未保存") : IMGUI_JP("保存済み"));

	// 対象ステートの選択(ファイル名ではなくステート名を表示し、未対応ステートは無効表示にする).
	const ActionTimelineSettings::StateDescriptor* cp_current = CurrentStateDescriptor();
	const char* current_label = cp_current ? AsUtf8(cp_current->DisplayName) : "--";
	if (ImGui::BeginCombo(IMGUI_JP("ステート"), current_label))
	{
		for (const auto& descriptor : ActionTimelineSettings::GetStateDescriptors())
		{
			const bool is_selected = descriptor.StateId == m_SelectedState;
			if (!descriptor.IsEditable())
			{
				std::string disabled_label = std::string(AsUtf8(descriptor.DisplayName)) + "  [" +
					AsUtf8(descriptor.UnsupportedNotice) + "]";
				ImGui::BeginDisabled(true);
				ImGui::Selectable(disabled_label.c_str(), false);
				ImGui::EndDisabled();
				continue;
			}
			if (ImGui::Selectable(AsUtf8(descriptor.DisplayName), is_selected) && !is_selected)
			{
				RequestSelectState(descriptor.StateId, Actor);
			}
		}
		ImGui::EndCombo();
	}

	if (m_PendingAction != PendingAction::None)
	{
		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.22f, 1.0f),
			IMGUI_JP("未保存の変更があります。保存してから切り替えますか？"));
		if (ImGui::Button(IMGUI_JP("保存して続行")))
		{
			m_IsSaveFailed = !SaveSelected();
			if (!m_IsSaveFailed) { ApplyPendingAction(Actor); }
		}
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("破棄して続行"))) { ApplyPendingAction(Actor); }
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("キャンセル"))) { CancelPendingConfirmation(); }
		ImGui::Separator();
	}

	if (m_IsSaveFailed) { ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), IMGUI_JP("保存に失敗しました.")); }
	if (m_IsLoadFailed) { ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), IMGUI_JP("読み込みに失敗しました(原本は保持されます).")); }

	ImGui::Separator();

	if (IsExtendedState())
	{
		if (IsPlayerModel) { DrawStateTracks(Actor); }
		else { ImGuiManager::Text("ステート編集とプレビューには player.mskn を選択してください."); }
	}
	if (!HasStateCapability(ActionTimelineSettings::StateCapability::ComboTiming))
	{
		ImGui::End();
		return;
	}

	// コンボタイミングの数値編集(タイムライン上でも調整可能).
	ImGuiManager::Tweak("コンボ受付開始", m_Data.ComboStartTime, 0.0f, 10.0f);
	ImGuiManager::Tweak("最低遷移時刻", m_Data.MinComboTransTime, 0.0f, 10.0f);
	ImGuiManager::Tweak("終了時刻", m_Data.ComboEndTime, 0.05f, 10.0f);

	ImGui::Separator();

	DrawTimeline(Actor);

	ImGui::Separator();

	if (HasStateCapability(ActionTimelineSettings::StateCapability::SwordWindows))
	{
		if (ImGui::Button(IMGUI_JP("判定区間を追加")))
		{
			m_Data.Windows.push_back({ m_ScrubSeconds, 0.1f });
			m_SelectedWindow = static_cast<int>(m_Data.Windows.size()) - 1;
		}

		for (size_t i = 0; i < m_Data.Windows.size(); ++i)
		{
			WindowParam& window = m_Data.Windows[i];
			ImGui::PushID(static_cast<int>(i));

			char label[32] = {};
			sprintf_s(label, IMGUI_JP("判定区間 %d##select"), static_cast<int>(i + 1));
			if (ImGui::SmallButton(label))
			{
				m_SelectedWindow = (m_SelectedWindow == static_cast<int>(i)) ? -1 : static_cast<int>(i);
			}
			ImGui::SameLine();

			ImGui::SliderFloat(IMGUI_JP("開始"), &window.Start, 0.0f, m_Data.ComboEndTime, "%.3f", ImGuiSliderFlags_AlwaysClamp);
			ImGui::SliderFloat(IMGUI_JP("長さ"), &window.Duration,
				ActionTimelineSettings::MIN_COLLIDER_WINDOW_DURATION, m_Data.ComboEndTime, "%.3f", ImGuiSliderFlags_AlwaysClamp);

			if (ImGui::SmallButton(IMGUI_JP("削除")))
			{
				m_Data.Windows.erase(m_Data.Windows.begin() + static_cast<ptrdiff_t>(i));
				m_SelectedWindow = -1;
				ImGui::PopID();
				break;
			}

			ImGui::PopID();
		}
	}

	if (IsExtendedState() && m_IsPreviewing) { ApplyScrub(Actor); }

	ImGui::End();
}

// スクラブ時刻を設定してプレビューへ反映する.
void ActionTimelineEditor::SetScrubSeconds(float Seconds, MmdlActor& Actor)
{
	const float end = IsDodge() ? m_Data.Tracks.Duration : m_Data.ComboEndTime;
	m_IsPlaying = false;
	m_IsPreviewing = true;
	m_ScrubSeconds = std::clamp(Seconds, 0.0f, end);
	Actor.ClearAnimationCrossFade();
	ApplyScrub(Actor);
}

// ステート切替を要求する.
bool ActionTimelineEditor::RequestSelectState(PlayerState::eID StateId, MmdlActor& Actor)
{
	const ActionTimelineSettings::StateDescriptor* cp_desc = ActionTimelineSettings::FindStateDescriptor(StateId);
	if (!cp_desc || !cp_desc->IsEditable() || StateId == m_SelectedState) { return false; }

	m_IsPlaying = false;
	m_PendingAction = PendingAction::SelectState;
	m_PendingStateSelection = StateId;
	if (!IsDirty())
	{
		ApplyPendingAction(Actor);
		return !m_IsLoadFailed;
	}
	return false;
}

// 未保存確認をキャンセルする.
void ActionTimelineEditor::CancelPendingConfirmation() noexcept
{
	m_PendingAction = PendingAction::None;
	m_PendingStateSelection = PlayerState::eID::None;
}

// 現在の選択ステートを再読込する.
bool ActionTimelineEditor::ReloadCurrent(MmdlActor* pActor)
{
	m_IsLoadFailed = !ScanFiles() || !LoadSelected(pActor);
	if (!m_IsLoadFailed) { m_IsSaveFailed = false; }
	return !m_IsLoadFailed;
}

// 専用タイムライン画面の入力とプレビューを更新する.
void ActionTimelineEditor::UpdateStandalone(MmdlActor& Actor, bool IsPlayerModel)
{
	m_IsPlayerModel = IsPlayerModel;
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12) { return; }

	std::array<TimelineTrackKind, 5> active_tracks{};
	const std::size_t active_track_count = GetActiveTimelineTracks(active_tracks);

	const float screen_width = static_cast<float>(p_dx12->GetBackBufferWidth());
	const float screen_height = static_cast<float>(p_dx12->GetBackBufferHeight());
	const EditorLayout layout = MakeEditorLayout(screen_width, screen_height, active_track_count);
	const DirectX::XMFLOAT2 cursor = Input::GetClientCursorPosition();
	const bool over_preview = Contains(layout.Preview, cursor.x, cursor.y) &&
		cursor.y >= layout.Preview.Y + 34.0f;
	const bool camera_drag = UpdatePreviewNavigation(over_preview);
	const bool click = !camera_drag && Input::IsKeyDown(VK_LBUTTON);
	const bool held = Input::IsKeyPress(VK_LBUTTON);
	const bool released = Input::IsKeyUp(VK_LBUTTON);

	if (!m_IsStandaloneInitialized)
	{
		m_IsLoadFailed = !LoadSelected(&Actor);
		if (!m_IsLoadFailed)
		{
			m_IsPreviewing = true;
			ApplyScrub(Actor);
		}
		m_IsStandaloneInitialized = true;
	}

	const auto request_action = [this, &Actor](PendingAction Action, PlayerState::eID TargetState)
	{
		m_IsPlaying = false;
		m_PendingAction = Action;
		m_PendingStateSelection = TargetState;
		if (!IsDirty()) { ApplyPendingAction(Actor); }
	};

	if (m_PendingAction != PendingAction::None)
	{
		if (click)
		{
			if (Contains(layout.DialogSaveButton, cursor.x, cursor.y))
			{
				m_IsSaveFailed = !SaveSelected();
				if (!m_IsSaveFailed)
				{
					m_IsClipReviewRequired = false;
					ApplyPendingAction(Actor);
				}
			}
			else if (Contains(layout.DialogDiscardButton, cursor.x, cursor.y))
			{
				ApplyPendingAction(Actor);
			}
			else if (Contains(layout.DialogCancelButton, cursor.x, cursor.y))
			{
				CancelPendingConfirmation();
			}
		}
		return;
	}

	if (Input::IsKeyDown(VK_F1) || Input::IsKeyDown(VK_F3) ||
		(click && Contains(layout.BackButton, cursor.x, cursor.y)))
	{
		request_action(PendingAction::Exit, PlayerState::eID::None);
		if (m_PendingAction == PendingAction::None) { return; }
	}
	if (m_PendingAction != PendingAction::None) { return; }

#if _DEBUG
	const EditorRect author_button{ layout.UndoButton.X - 192.0f, layout.UndoButton.Y, 114.0f, layout.UndoButton.Height };
	if (IsPlayerModel && click && Contains(author_button, cursor.x, cursor.y))
	{
		m_IsPlaying = false;
		SetClipAuthoring(true);
		return;
	}
#endif

	const bool control = Input::IsKeyPress(VK_CONTROL) || Input::IsKeyPress(VK_LCONTROL) || Input::IsKeyPress(VK_RCONTROL);
	const bool shift = Input::IsKeyPress(VK_SHIFT) || Input::IsKeyPress(VK_LSHIFT) || Input::IsKeyPress(VK_RSHIFT);
	if (control && Input::IsKeyDown('Z')) {
		if (shift) { m_Commands.Redo(); }
		else { m_Commands.Undo(); }
		if (m_IsPreviewing) { ApplyScrub(Actor); }
	}
	else if (control && Input::IsKeyDown('Y')) {
		m_Commands.Redo();
		if (m_IsPreviewing) { ApplyScrub(Actor); }
	}
	else if (control && Input::IsKeyDown('S') && !m_IsLoadFailed) {
		m_IsSaveFailed = !SaveSelected();
		if (!m_IsSaveFailed) { m_IsClipReviewRequired = false; }
	}

	// 左サイドバーのステート選択(未対応ステートはクリックを受け付けない).
	const auto descriptors = ActionTimelineSettings::GetStateDescriptors();
	if (click && cursor.x <= layout.SidebarWidth && cursor.y >= 80.0f && cursor.y < layout.BackButton.Y)
	{
		for (std::size_t i = 0; i < descriptors.size(); ++i)
		{
			if (!descriptors[i].IsEditable() || descriptors[i].StateId == m_SelectedState) { continue; }
			if (Contains(StateButtonRect(layout, i), cursor.x, cursor.y))
			{
				request_action(PendingAction::SelectState, descriptors[i].StateId);
				break;
			}
		}
	}

	const bool can_save = !m_IsLoadFailed && !m_SelectedPath.empty();
	const bool has_sword_windows = HasStateCapability(ActionTimelineSettings::StateCapability::SwordWindows);

	if (click && Contains(layout.UndoButton, cursor.x, cursor.y)) {
		m_Commands.Undo();
		if (m_IsPreviewing) { ApplyScrub(Actor); }
	}
	else if (click && Contains(layout.RedoButton, cursor.x, cursor.y)) {
		m_Commands.Redo();
		if (m_IsPreviewing) { ApplyScrub(Actor); }
	}
	else if (can_save && click && Contains(layout.SaveButton, cursor.x, cursor.y)) {
		m_IsSaveFailed = !SaveSelected();
		if (!m_IsSaveFailed) { m_IsClipReviewRequired = false; }
	}
	else if (click && Contains(layout.ReloadButton, cursor.x, cursor.y)) {
		request_action(PendingAction::Reload, PlayerState::eID::None);
	}
	else if (IsExtendedState() && click && Contains(layout.PreviousClipButton, cursor.x, cursor.y)) {
		CycleClip(Actor, -1);
	}
	else if (IsExtendedState() && click && Contains(layout.NextClipButton, cursor.x, cursor.y)) {
		CycleClip(Actor, 1);
	}

	const float end = IsDodge() ? m_Data.Tracks.Duration : m_Data.ComboEndTime;

	if (click && Contains(layout.PreviousFrameButton, cursor.x, cursor.y))
	{
		SetScrubSeconds(m_ScrubSeconds - EDITOR_FRAME_SECONDS, Actor);
	}
	else if (click && Contains(layout.PlayButton, cursor.x, cursor.y))
	{
		m_IsPlaying = !m_IsPlaying;
		m_IsPreviewing = true;
		if (m_IsPlaying)
		{
			if (m_ScrubSeconds >= end) { m_ScrubSeconds = 0.0f; }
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
		SetScrubSeconds(m_ScrubSeconds + EDITOR_FRAME_SECONDS, Actor);
	}
	else if (has_sword_windows && click && Contains(layout.AddWindowButton, cursor.x, cursor.y))
	{
		const SettingsData previous = m_Data;
		const float start = std::clamp(m_ScrubSeconds, 0.0f,
			(std::max)(0.0f, m_Data.ComboEndTime - ActionTimelineSettings::MIN_COLLIDER_WINDOW_DURATION));
		const float duration = (std::min)(0.08f,
			(std::max)(ActionTimelineSettings::MIN_COLLIDER_WINDOW_DURATION, m_Data.ComboEndTime - start));
		m_Data.Windows.push_back({start, duration});
		m_SelectedWindow = static_cast<int>(m_Data.Windows.size()) - 1;
		m_InspectorField = InspectorField::WindowStart;
		try {
			m_Commands.Execute(std::make_unique<TimelineStateCommand>(this, previous, m_Data, "判定区間追加"));
		}
		catch (...) { m_Data = previous; m_SelectedWindow = -1; throw; }
		m_IsPreviewing = true;
		ApplyScrub(Actor);
	}
	else if (has_sword_windows && click && Contains(layout.DeleteWindowButton, cursor.x, cursor.y) &&
		m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size()))
	{
		const SettingsData previous = m_Data;
		m_Data.Windows.erase(m_Data.Windows.begin() + m_SelectedWindow);
		m_SelectedWindow = -1;
		try {
			m_Commands.Execute(std::make_unique<TimelineStateCommand>(this, previous, m_Data, "判定区間削除"));
		}
		catch (...) { m_Data = previous; throw; }
		m_IsPreviewing = true;
		ApplyScrub(Actor);
	}
	else if (click && Contains(layout.SnapButton, cursor.x, cursor.y)) { m_IsSnapEnabled = !m_IsSnapEnabled; }
	else if (click && Contains(layout.ZoomOutButton, cursor.x, cursor.y)) { m_TimelineZoom = (std::max)(1.0f, m_TimelineZoom / 1.25f); }
	else if (click && Contains(layout.ZoomInButton, cursor.x, cursor.y)) { m_TimelineZoom = (std::min)(12.0f, m_TimelineZoom * 1.25f); }
	else if (click && Contains(layout.ZoomFitButton, cursor.x, cursor.y)) { m_TimelineZoom = 1.0f; m_TimelineScrollSeconds = 0.0f; }

	std::array<InspectorField, 16> inspector_fields{};
	const std::size_t inspector_count = GetInspectorFields(inspector_fields);
	const std::size_t inspector_visible = static_cast<std::size_t>((std::max)(1.0f,
		std::floor((layout.Inspector.Height - 146.0f) / 46.0f)));
	m_InspectorScrollRows = std::clamp(m_InspectorScrollRows, 0,
		(std::max)(0, static_cast<int>(inspector_count) - static_cast<int>(inspector_visible)));
	for (std::size_t i = 0; click && i < inspector_count; ++i)
	{
		if (i < static_cast<std::size_t>(m_InspectorScrollRows) ||
			i >= static_cast<std::size_t>(m_InspectorScrollRows) + inspector_visible) { continue; }
		const EditorRect row = InspectorRowRect(layout, i - static_cast<std::size_t>(m_InspectorScrollRows));
		const InspectorField field = inspector_fields[i];
		if (IsToggleInspectorField(field))
		{
			if (Contains(InspectorToggleRect(row), cursor.x, cursor.y) || Contains(row, cursor.x, cursor.y))
			{
				m_InspectorField = field;
				AdjustInspectorValue(Actor, 1.0f);
				break;
			}
			continue;
		}
		if (Contains(InspectorMinusRect(row), cursor.x, cursor.y)) {
			m_InspectorField = field;
			AdjustInspectorValue(Actor, -1.0f);
			break;
		}
		if (Contains(InspectorPlusRect(row), cursor.x, cursor.y)) {
			m_InspectorField = field;
			AdjustInspectorValue(Actor, 1.0f);
			break;
		}
		if (Contains(row, cursor.x, cursor.y)) { m_InspectorField = field; }
	}

	const float time_max = TimeMax();
	const float visible_time = (std::max)(0.1f, time_max / m_TimelineZoom);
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
			(std::max)(0, static_cast<int>(inspector_count) - static_cast<int>(inspector_visible)));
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
			const float next_visible = (std::max)(0.1f, time_max / m_TimelineZoom);
			m_TimelineScrollSeconds = anchor_time - anchor_ratio * next_visible;
		}
		Input::SetWheelDirection(0);
	}
	else if (wheel != 0) { Input::SetWheelDirection(0); }

	bool clicked_track = false;
	for (std::size_t row = 0; row < active_track_count; ++row)
	{
		if (cursor.y >= layout.TrackRows[row].Y && cursor.y <= layout.TrackRows[row].Y + layout.TrackRows[row].Height)
		{
			clicked_track = true;
			break;
		}
	}
	const bool clicked_time_area = click && (Contains(layout.Ruler, cursor.x, cursor.y) || clicked_track);
	if (clicked_time_area && cursor.x >= layout.Chart.X && cursor.x <= layout.Chart.X + layout.Chart.Width)
	{
		const float time = x_to_time(cursor.x);
		float target_scrub = std::clamp(SnapTime(time, m_IsSnapEnabled), 0.0f, end);
		m_DragMode = DragMode::Scrub;
		m_DragMoved = false;
		m_DragStartCursorX = cursor.x;
		m_DragWindow = -1;
		m_IsPlaying = false;
		m_IsPreviewing = true;

		for (std::size_t row = 0; row < active_track_count; ++row)
		{
			if (cursor.y < layout.TrackRows[row].Y || cursor.y > layout.TrackRows[row].Y + layout.TrackRows[row].Height) { continue; }
			const TimelineTrackKind kind = active_tracks[row];
			if (kind == TimelineTrackKind::Motion)
			{
				if (HasStateCapability(ActionTimelineSettings::StateCapability::AttackMotion) && m_Data.OverrideMotion)
				{
					const float rush_end_x = time_to_x(m_Data.ComboEndTime * m_Data.Tracks.RushPhase);
					if (std::abs(cursor.x - rush_end_x) <= EDITOR_HANDLE_WIDTH)
					{
						m_DragMode = DragMode::MoveRushPhase;
						m_InspectorField = InspectorField::RushPhase;
					}
					else { m_InspectorField = InspectorField::MovementDistance; }
				}
				else
				{
					m_InspectorField = IsDodge() ? InspectorField::MovementDistance : InspectorField::ToggleOverrideMotion;
				}
			}
			else if (kind == TimelineTrackKind::SwordWindows)
			{
				bool hit_window = false;
				for (std::size_t i = 0; i < m_Data.Windows.size(); ++i)
				{
					const WindowParam& window = m_Data.Windows[i];
					const float start_x = time_to_x(window.Start);
					const float raw_end_x = time_to_x(window.Start + window.Duration);
					const float block_end_x = (std::max)(start_x + 6.0f, raw_end_x);
					if ((raw_end_x - start_x) > EDITOR_HANDLE_WIDTH * 1.5f &&
						std::abs(cursor.x - start_x) <= EDITOR_HANDLE_WIDTH)
					{
						m_DragMode = DragMode::ResizeWindowStart;
						m_DragWindow = static_cast<int>(i);
						m_DragGrabOffset = window.Start + window.Duration;
						m_SelectedWindow = static_cast<int>(i);
						m_InspectorField = InspectorField::WindowStart;
						target_scrub = window.Start;
						hit_window = true;
						break;
					}
					if ((raw_end_x - start_x) > EDITOR_HANDLE_WIDTH * 1.5f &&
						std::abs(cursor.x - raw_end_x) <= EDITOR_HANDLE_WIDTH)
					{
						m_DragMode = DragMode::ResizeWindow;
						m_DragWindow = static_cast<int>(i);
						m_SelectedWindow = static_cast<int>(i);
						m_InspectorField = InspectorField::WindowDuration;
						target_scrub = window.Start;
						hit_window = true;
						break;
					}
					if (cursor.x >= start_x - 3.0f && cursor.x <= block_end_x + 3.0f)
					{
						m_DragMode = DragMode::MoveWindow;
						m_DragWindow = static_cast<int>(i);
						m_DragGrabOffset = time - window.Start;
						m_SelectedWindow = static_cast<int>(i);
						m_InspectorField = InspectorField::WindowStart;
						// 1ms等の極小窓をクリックした際も有効姿勢を即座に確認できるよう窓内へ合わせる.
						target_scrub = std::clamp(time, window.Start, window.Start + window.Duration * 0.5f);
						hit_window = true;
						break;
					}
				}
				if (!hit_window) { m_SelectedWindow = -1; }
			}
			else if (kind == TimelineTrackKind::ComboTiming)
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
			else if (kind == TimelineTrackKind::Invincibility)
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
		m_ScrubSeconds = target_scrub;
		Actor.ClearAnimationCrossFade();
		ApplyScrub(Actor);
	}

	if (m_DragMode != DragMode::None && held &&
		(m_DragMode == DragMode::Scrub || cursor.x >= layout.Chart.X))
	{
		if (std::abs(cursor.x - m_DragStartCursorX) >= DRAG_START_THRESHOLD_PX)
		{
			m_DragMoved = true;
		}
		if (m_DragMode == DragMode::Scrub || m_DragMoved)
		{
			constexpr float MIN_DURATION = ActionTimelineSettings::MIN_COLLIDER_WINDOW_DURATION;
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
					window.Start = std::clamp(time - m_DragGrabOffset, 0.0f, (std::max)(0.0f, m_Data.ComboEndTime - window.Duration));
					m_ScrubSeconds = window.Start;
				}
				break;
			case DragMode::ResizeWindowStart:
				if (m_DragWindow >= 0 && m_DragWindow < static_cast<int>(m_Data.Windows.size())) {
					WindowParam& window = m_Data.Windows[static_cast<std::size_t>(m_DragWindow)];
					window.Start = std::clamp(time, 0.0f, (std::max)(0.0f, m_DragGrabOffset - MIN_DURATION));
					window.Duration = (std::max)(MIN_DURATION, m_DragGrabOffset - window.Start);
					m_ScrubSeconds = window.Start;
				}
				break;
			case DragMode::ResizeWindow:
				if (m_DragWindow >= 0 && m_DragWindow < static_cast<int>(m_Data.Windows.size())) {
					WindowParam& window = m_Data.Windows[static_cast<std::size_t>(m_DragWindow)];
					window.Duration = std::clamp(time - window.Start, MIN_DURATION,
						(std::max)(MIN_DURATION, m_Data.ComboEndTime - window.Start));
					m_ScrubSeconds = window.Start;
				}
				break;
			case DragMode::MoveComboStart:
				m_Data.ComboStartTime = std::clamp(time, 0.0f, m_Data.MinComboTransTime);
				break;
			case DragMode::MoveComboEnd:
				m_Data.ComboEndTime = (std::max)((std::max)(0.05f, m_Data.MinComboTransTime), time);
				break;
			case DragMode::MoveMinTrans:
				m_Data.MinComboTransTime = std::clamp(time, m_Data.ComboStartTime, m_Data.ComboEndTime);
				break;
			case DragMode::MoveInvincibilityStart:
				m_Data.Tracks.InvincibleStart = std::clamp(time, 0.0f, m_Data.Tracks.InvincibleEnd);
				m_ScrubSeconds = m_Data.Tracks.InvincibleStart;
				break;
			case DragMode::MoveInvincibilityEnd:
				m_Data.Tracks.InvincibleEnd = std::clamp(time, m_Data.Tracks.InvincibleStart, m_Data.Tracks.Duration);
				m_ScrubSeconds = (std::max)(0.0f, m_Data.Tracks.InvincibleEnd - 0.001f);
				break;
			case DragMode::MoveRushPhase:
				if (m_Data.ComboEndTime > 0.0f) {
					m_Data.Tracks.RushPhase = std::clamp(time / m_Data.ComboEndTime, 0.1f, 1.0f);
					m_Data.OverrideMotion = true;
				}
				break;
			default:
				break;
			}
			ClampSettings(m_Data);
			if (m_DragMode != DragMode::Scrub) { m_IsPreviewing = true; }
			ApplyScrub(Actor);
		}
	}

	if (released && m_DragMode != DragMode::None) { CommitDrag(); }

	if (!control && Input::IsKeyDown(VK_SPACE))
	{
		m_IsPlaying = !m_IsPlaying;
		m_IsPreviewing = true;
		if (m_IsPlaying && m_ScrubSeconds >= end) { m_ScrubSeconds = 0.0f; }
	}
	if (!control && Input::IsKeyDown(VK_LEFT)) {
		SetScrubSeconds(m_ScrubSeconds - EDITOR_FRAME_SECONDS, Actor);
	}
	if (!control && Input::IsKeyDown(VK_RIGHT)) {
		SetScrubSeconds(m_ScrubSeconds + EDITOR_FRAME_SECONDS, Actor);
	}
	if (has_sword_windows && Input::IsKeyDown(VK_DELETE) &&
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

	const float delta = GameTime::GetDeltaTime();
	if (m_IsPlaying && std::isfinite(delta) && delta > 0.0f)
	{
		m_ScrubSeconds += delta;
		if (m_ScrubSeconds >= end) { m_ScrubSeconds = end; m_IsPlaying = false; }
		m_IsPreviewing = true;
		ApplyScrub(Actor);
	}
	m_ScrubSeconds = std::clamp(m_ScrubSeconds, 0.0f, end);
	const float final_visible_time = (std::max)(0.1f, time_max / m_TimelineZoom);
	m_TimelineScrollSeconds = std::clamp(m_TimelineScrollSeconds, 0.0f, (std::max)(0.0f, time_max - final_visible_time));
	if (m_IsPreviewing) { ApplyScrub(Actor); }
}

// プレビュー用の視点を描画へ反映する.
void ActionTimelineEditor::ApplyPreviewCamera(DirectX12& Device, const CameraBase& BaseCamera) const
{
#if _DEBUG
	const float distance{ m_IsClipAuthoring ? 0.0f : PreviewDistance(m_ScrubSeconds) };
#else
	const float distance{ PreviewDistance(m_ScrubSeconds) };
#endif
	if (!m_IsPreviewCameraAdjusted) {
		const float shift_x{ IsDodge() ? distance - PREVIEW_DODGE_SHIFT_X : 0.0f };
		const float shift_y{ IsDodge() ? PREVIEW_DODGE_OFFSET_Y : 0.0f };
		DirectX::XMFLOAT3 eye{ BaseCamera.GetPosition() };
		eye.x += shift_x;
		eye.y += shift_y;
		Device.SetCamera(DirectX::XMMatrixTranslation(-shift_x, -shift_y, 0.0f) * BaseCamera.GetViewMatrix(),
			BaseCamera.GetProjMatrix(), eye);
		return;
	}

	const auto rotation = DirectX::XMMatrixRotationRollPitchYaw(m_PreviewCameraPitch, m_PreviewCameraYaw, 0.0f);
	const auto target = DirectX::XMVectorSet(
		m_PreviewCameraTarget.x + distance, m_PreviewCameraTarget.y, m_PreviewCameraTarget.z, 0.0f);
	const auto eye = DirectX::XMVectorSubtract(target, DirectX::XMVectorScale(rotation.r[2], m_PreviewCameraDistance));
	DirectX::XMFLOAT3 eye_position{};
	DirectX::XMStoreFloat3(&eye_position, eye);
	Device.SetCamera(DirectX::XMMatrixLookAtLH(eye, target, rotation.r[1]), BaseCamera.GetProjMatrix(), eye_position);
}

#if _DEBUG
// 制作モードでは移動オフセットを除いてPlayerへ視点を合わせる.
void ActionTimelineEditor::SetClipAuthoring(bool Enabled) noexcept
{
	m_IsClipAuthoring = Enabled;
	m_PreviewGesture = PreviewGesture::None;
	m_IsPreviewCameraAdjusted = Enabled;
	if (Enabled)
	{
		m_PreviewCameraTarget = { 0.0f, 1.0f, 0.0f };
		m_PreviewCameraDistance = 4.4f;
		m_PreviewCameraYaw = 1.23f;
		m_PreviewCameraPitch = PREVIEW_PITCH;
	}
}

// 制作パネルの外から始めた入力で既存のプレビューカメラを操作する.
void ActionTimelineEditor::UpdateClipAuthoringCamera()
{
	UpdatePreviewNavigation(!ImGui::GetIO().WantCaptureMouse && Input::IsCursorInWindow());
}
#endif

// プレビュー上のマウス操作と被写体へのフォーカスを更新する.
bool ActionTimelineEditor::UpdatePreviewNavigation(bool IsHovered)
{
	const HWND active{ GetActiveWindow() };
	if (!active || GetForegroundWindow() != active || m_PendingAction != PendingAction::None ||
		m_DragMode != DragMode::None) {
		m_PreviewGesture = PreviewGesture::None;
		return false;
	}

	const bool alt{ Input::IsKeyPress(VK_LMENU) || Input::IsKeyPress(VK_RMENU) };
	if (m_PreviewGesture == PreviewGesture::Orbit && !Input::IsKeyPress(VK_LBUTTON) ||
		m_PreviewGesture == PreviewGesture::Pan && !Input::IsKeyPress(VK_MBUTTON) ||
		(m_PreviewGesture == PreviewGesture::Dolly || m_PreviewGesture == PreviewGesture::Fly) &&
		!Input::IsKeyPress(VK_RBUTTON)) {
		m_PreviewGesture = PreviewGesture::None;
	}

	// ボタンを押した場所でドラッグ先を決め、離すまで別のペインへ渡さない.
	bool started{ false };
	if (IsHovered && m_PreviewGesture == PreviewGesture::None) {
		if (alt && Input::IsKeyDown(VK_LBUTTON)) { m_PreviewGesture = PreviewGesture::Orbit; }
		else if (Input::IsKeyDown(VK_MBUTTON)) { m_PreviewGesture = PreviewGesture::Pan; }
		else if (Input::IsKeyDown(VK_RBUTTON)) {
			m_PreviewGesture = alt ? PreviewGesture::Dolly : PreviewGesture::Fly;
		}
		started = m_PreviewGesture != PreviewGesture::None;
	}
	const int wheel{ IsHovered ? Input::GetWheelDirection() : 0 };
	const bool focus{ IsHovered && Input::IsKeyDown('F') &&
		!alt && !Input::IsKeyPress(VK_CONTROL) && m_PreviewGesture == PreviewGesture::None };
	if (m_PreviewGesture == PreviewGesture::None && wheel == 0 && !focus) { return false; }
	if (!m_IsPreviewCameraAdjusted) {
		m_PreviewCameraTarget = IsDodge()
			? DirectX::XMFLOAT3{ PREVIEW_TARGET_X - PREVIEW_DODGE_SHIFT_X, PREVIEW_TARGET_Y + PREVIEW_DODGE_OFFSET_Y, 0.0f }
			: DirectX::XMFLOAT3{ PREVIEW_TARGET_X - PreviewDistance(m_ScrubSeconds), PREVIEW_TARGET_Y, 0.0f };
		m_IsPreviewCameraAdjusted = true;
	}
	if (focus) {
		m_PreviewCameraTarget = { 0.0f, 1.05f, 0.0f };
		m_PreviewCameraDistance = PREVIEW_DISTANCE;
	}
	if (wheel != 0) {
		m_PreviewCameraDistance = std::clamp(m_PreviewCameraDistance * std::exp(-static_cast<float>(wheel) * PREVIEW_WHEEL_RATE),
			2.0f, 50.0f);
		Input::SetWheelDirection(0);
	}
	if (started) { return true; }

	const auto delta = Input::GetClientCursorDelta();
	const auto old_rotation = DirectX::XMMatrixRotationRollPitchYaw(m_PreviewCameraPitch, m_PreviewCameraYaw, 0.0f);
	if (m_PreviewGesture == PreviewGesture::Orbit || m_PreviewGesture == PreviewGesture::Fly) {
		m_PreviewCameraYaw = DirectX::XMScalarModAngle(m_PreviewCameraYaw + delta.x * PREVIEW_ROTATION_RATE);
		m_PreviewCameraPitch = std::clamp(m_PreviewCameraPitch + delta.y * PREVIEW_ROTATION_RATE, -1.5f, 1.5f);
	}
	if (m_PreviewGesture == PreviewGesture::Pan) {
		const auto motion = DirectX::XMVectorScale(
			DirectX::XMVectorAdd(DirectX::XMVectorScale(old_rotation.r[0], -delta.x),
				DirectX::XMVectorScale(old_rotation.r[1], delta.y)), m_PreviewCameraDistance * PREVIEW_PAN_RATE);
		DirectX::XMStoreFloat3(&m_PreviewCameraTarget, DirectX::XMVectorAdd(
			DirectX::XMLoadFloat3(&m_PreviewCameraTarget), motion));
	}
	else if (m_PreviewGesture == PreviewGesture::Dolly) {
		m_PreviewCameraDistance = std::clamp(m_PreviewCameraDistance * std::exp(delta.y * PREVIEW_ROTATION_RATE), 2.0f, 50.0f);
	}
	else if (m_PreviewGesture == PreviewGesture::Fly) {
		// 右ドラッグはカメラ位置から向きだけを変え、WASDとQ/Eで移動する.
		const auto rotation = DirectX::XMMatrixRotationRollPitchYaw(m_PreviewCameraPitch, m_PreviewCameraYaw, 0.0f);
		const auto axis = [](int Positive, int Negative) {
			return static_cast<float>(Input::IsKeyPress(Positive)) - static_cast<float>(Input::IsKeyPress(Negative));
		};
		const auto travel = DirectX::XMVectorAdd(
			DirectX::XMVectorAdd(DirectX::XMVectorScale(rotation.r[2], axis('W', 'S')),
				DirectX::XMVectorScale(rotation.r[0], axis('D', 'A'))),
			DirectX::XMVectorSet(0.0f, axis('E', 'Q'), 0.0f, 0.0f));
		const float speed{ Input::IsKeyPress(VK_SHIFT) ? 12.0f : 4.0f };
		const auto turn = DirectX::XMVectorScale(DirectX::XMVectorSubtract(rotation.r[2], old_rotation.r[2]),
			m_PreviewCameraDistance);
		DirectX::XMStoreFloat3(&m_PreviewCameraTarget, DirectX::XMVectorAdd(
			DirectX::XMLoadFloat3(&m_PreviewCameraTarget),
			DirectX::XMVectorAdd(turn, DirectX::XMVectorScale(travel, speed * GameTime::GetDeltaTime()))));
	}
	return m_PreviewGesture != PreviewGesture::None;
}

// 未保存の変更を確認したあと、選択・再読込・終了を実行する.
void ActionTimelineEditor::ApplyPendingAction(MmdlActor& Actor)
{
	const PendingAction action = m_PendingAction;
	const PlayerState::eID target_state = m_PendingStateSelection;
	CancelPendingConfirmation();
	m_IsSaveFailed = false;

	if (action == PendingAction::SelectState)
	{
		const ActionTimelineSettings::StateDescriptor* cp_desc = ActionTimelineSettings::FindStateDescriptor(target_state);
		if (!cp_desc || !cp_desc->IsEditable()) { return; }
		const PlayerState::eID previous_state = m_SelectedState;
		const std::string previous_file = m_SelectedFile;
		const std::filesystem::path previous_path = m_SelectedPath;
		m_SelectedState = target_state;
		m_SelectedFile  = cp_desc->SelectionKey;
		m_SelectedPath  = cp_desc->SettingsPath;
		m_IsLoadFailed = !LoadSelected(&Actor);
		if (m_IsLoadFailed)
		{
			m_SelectedState = previous_state;
			m_SelectedFile  = previous_file;
			m_SelectedPath  = previous_path;
		}
		else
		{
			m_IsSaveFailed = false;
			m_IsPreviewing = true;
			ApplyScrub(Actor);
		}
		return;
	}
	if (action == PendingAction::Reload)
	{
		if (ReloadCurrent(&Actor))
		{
			m_IsPreviewing = true;
			ApplyScrub(Actor);
		}
		return;
	}
	if (action == PendingAction::Exit)
	{
		if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
#if _DEBUG
			p_scene_manager->LoadScene(SceneManager::eList::DevelopMain);
#else
			p_scene_manager->LoadScene(SceneManager::eList::MainScene);
#endif
		}
	}
}

// 現在のステートで有効なタイムライントラックを並べる(無効な行は隠す).
std::size_t ActionTimelineEditor::GetActiveTimelineTracks(std::array<TimelineTrackKind, 5>& OutTracks) const noexcept
{
	using ActionTimelineSettings::StateCapability;
	std::size_t count = 0;
	const auto add = [&OutTracks, &count](TimelineTrackKind Kind) {
		if (count < OutTracks.size()) { OutTracks[count++] = Kind; }
	};

	if (!IsExtendedState()) { return 0; }
	if (HasStateCapability(StateCapability::ClipAndSpeed)) { add(TimelineTrackKind::Animation); }
	if (HasStateCapability(StateCapability::AttackMotion) || HasStateCapability(StateCapability::DodgeMotion))
	{
		add(TimelineTrackKind::Motion);
	}
	if (HasStateCapability(StateCapability::SwordWindows))  { add(TimelineTrackKind::SwordWindows); }
	if (HasStateCapability(StateCapability::ComboTiming))   { add(TimelineTrackKind::ComboTiming); }
	if (HasStateCapability(StateCapability::Invincibility)) { add(TimelineTrackKind::Invincibility); }
	return count;
}

// 右側インスペクターに表示する有効な項目だけを固定配列へ並べる.
std::size_t ActionTimelineEditor::GetInspectorFields(std::array<InspectorField, 16>& OutFields) const noexcept
{
	using ActionTimelineSettings::StateCapability;
	std::size_t count = 0;
	const auto add = [&OutFields, &count](InspectorField Field) {
		if (count < OutFields.size()) { OutFields[count++] = Field; }
	};

	if (!IsExtendedState()) { return 0; }

	if (HasStateCapability(StateCapability::SwordWindows) &&
		m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size()))
	{
		add(InspectorField::WindowStart);
		add(InspectorField::WindowDuration);
	}

	if (HasStateCapability(StateCapability::ClipAndSpeed))
	{
		add(InspectorField::PlaybackSpeed);
		if (HasStateCapability(StateCapability::DodgeMotion))
		{
			add(InspectorField::BlendDuration);
		}
		else
		{
			add(InspectorField::ToggleOverrideBlend);
			if (m_Data.OverrideBlend) { add(InspectorField::BlendDuration); }
		}
	}

	if (HasStateCapability(StateCapability::AttackMotion))
	{
		add(InspectorField::ToggleOverrideMotion);
		if (m_Data.OverrideMotion)
		{
			add(InspectorField::MovementDistance);
			add(InspectorField::RushPhase);
		}
	}
	else if (HasStateCapability(StateCapability::DodgeMotion))
	{
		add(InspectorField::MovementDistance);
		add(InspectorField::ComboEnd);
		add(InspectorField::ToggleDodgeCurve);
	}

	if (HasStateCapability(StateCapability::Invincibility))
	{
		add(InspectorField::InvincibleStart);
		add(InspectorField::InvincibleEnd);
	}

	if (HasStateCapability(StateCapability::ComboTiming))
	{
		add(InspectorField::ComboStart);
		add(InspectorField::MinComboTime);
		add(InspectorField::ComboEnd);
	}

	if (HasStateCapability(StateCapability::SwordWindows))
	{
		add(InspectorField::RightSwordRadius);
		add(InspectorField::RightSwordShift);
		add(InspectorField::LeftSwordRadius);
		add(InspectorField::LeftSwordShift);
	}

	return count;
}

// トグル形式のインスペクター項目か判定する.
bool ActionTimelineEditor::IsToggleInspectorField(InspectorField Field) const noexcept
{
	return Field == InspectorField::ToggleOverrideBlend ||
		Field == InspectorField::ToggleOverrideMotion ||
		Field == InspectorField::ToggleDodgeCurve;
}

// インスペクター項目の現在値を表示用文字列へ整形する.
std::string ActionTimelineEditor::FormatInspectorValue(InspectorField Field) const
{
	switch (Field)
	{
	case InspectorField::WindowStart:
		return m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size())
			? FormatFloat(m_Data.Windows[static_cast<std::size_t>(m_SelectedWindow)].Start, 3) + " s" : "--";
	case InspectorField::WindowDuration:
		return m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size())
			? FormatFloat(m_Data.Windows[static_cast<std::size_t>(m_SelectedWindow)].Duration, 3) + " s" : "--";
	case InspectorField::PlaybackSpeed:
		if (HasStateCapability(ActionTimelineSettings::StateCapability::ComboTiming))
		{
			const float combat_min = ActionTimelineSettings::CalcCombatPlaybackSpeed(m_Data.Tracks.Speed, 0);
			const float combat_max = ActionTimelineSettings::CalcCombatPlaybackSpeed(m_Data.Tracks.Speed, 100);
			return "x" + FormatFloat(m_Data.Tracks.Speed, 2) +
				TIMELINE_UTF8(" (実戦 x") + FormatFloat(combat_min, 2) + "~" + FormatFloat(combat_max, 2) + ")";
		}
		return "x" + FormatFloat(m_Data.Tracks.Speed, 2);
	case InspectorField::ToggleOverrideBlend:
		return m_Data.OverrideBlend ? TIMELINE_UTF8("ON (個別指定)") : TIMELINE_UTF8("OFF (自動ブレンド)");
	case InspectorField::BlendDuration:
		return FormatFloat(m_Data.Tracks.Blend, 3) + " s";
	case InspectorField::ToggleOverrideMotion:
		return m_Data.OverrideMotion ? TIMELINE_UTF8("ON (距離・区間指定)") : TIMELINE_UTF8("OFF (ボス距離追従)");
	case InspectorField::MovementDistance:
		return FormatFloat(m_Data.Tracks.Distance, 2) + " m";
	case InspectorField::RushPhase:
		return FormatFloat(m_Data.Tracks.RushPhase * 100.0f, 0) + " %";
	case InspectorField::ToggleDodgeCurve:
		return m_Data.Tracks.UseDodgeCurve ? TIMELINE_UTF8("既存の回避曲線") : TIMELINE_UTF8("等速");
	case InspectorField::ComboStart:
		return FormatFloat(m_Data.ComboStartTime, 3) + " s";
	case InspectorField::MinComboTime:
		return FormatFloat(m_Data.MinComboTransTime, 3) + " s";
	case InspectorField::ComboEnd:
		return FormatFloat(IsDodge() ? m_Data.Tracks.Duration : m_Data.ComboEndTime, 3) + " s";
	case InspectorField::InvincibleStart:
		return FormatFloat(m_Data.Tracks.InvincibleStart, 3) + " s";
	case InspectorField::InvincibleEnd:
		return FormatFloat(m_Data.Tracks.InvincibleEnd, 3) + " s";
	case InspectorField::RightSwordRadius:
		return "x" + FormatFloat(m_Data.Sword.RightRadiusScale, 2);
	case InspectorField::RightSwordShift:
		return FormatFloat(m_Data.Sword.RightShift, 2);
	case InspectorField::LeftSwordRadius:
		return "x" + FormatFloat(m_Data.Sword.LeftRadiusScale, 2);
	case InspectorField::LeftSwordShift:
		return FormatFloat(m_Data.Sword.LeftShift, 2);
	default:
		return "";
	}
}

// インスペクター項目の表示名を取得する.
const char* ActionTimelineEditor::GetInspectorLabel(InspectorField Field) const noexcept
{
	switch (Field)
	{
	case InspectorField::WindowStart:          return TIMELINE_UTF8("選択窓の開始時刻");
	case InspectorField::WindowDuration:       return TIMELINE_UTF8("選択窓の持続時間");
	case InspectorField::PlaybackSpeed:        return IsDodge() ? TIMELINE_UTF8("再生倍率") : TIMELINE_UTF8("基準再生倍率");
	case InspectorField::ToggleOverrideBlend:  return TIMELINE_UTF8("入口ブレンド上書き");
	case InspectorField::BlendDuration:        return TIMELINE_UTF8("入口ブレンド時間");
	case InspectorField::ToggleOverrideMotion: return TIMELINE_UTF8("踏み込み個別設定");
	case InspectorField::MovementDistance:     return IsDodge() ? TIMELINE_UTF8("回避距離") : TIMELINE_UTF8("踏み込み距離");
	case InspectorField::RushPhase:            return TIMELINE_UTF8("踏み込む区間の割合");
	case InspectorField::ToggleDodgeCurve:     return TIMELINE_UTF8("移動速度の補間");
	case InspectorField::ComboStart:           return TIMELINE_UTF8("コンボ受付開始");
	case InspectorField::MinComboTime:         return TIMELINE_UTF8("次段への最短遷移時刻");
	case InspectorField::ComboEnd:             return IsDodge() ? TIMELINE_UTF8("回避の継続時間") : TIMELINE_UTF8("アクション終了時刻");
	case InspectorField::InvincibleStart:      return TIMELINE_UTF8("無敵の開始時刻");
	case InspectorField::InvincibleEnd:        return TIMELINE_UTF8("無敵の終了時刻");
	case InspectorField::RightSwordRadius:     return TIMELINE_UTF8("右剣 判定半径倍率");
	case InspectorField::RightSwordShift:      return TIMELINE_UTF8("右剣 判定位置オフセット");
	case InspectorField::LeftSwordRadius:      return TIMELINE_UTF8("左剣 判定半径倍率");
	case InspectorField::LeftSwordShift:       return TIMELINE_UTF8("左剣 判定位置オフセット");
	default: return "";
	}
}

// インスペクター値の変更をUndo可能な操作として記録する.
void ActionTimelineEditor::AdjustInspectorValue(MmdlActor& Actor, float Direction)
{
	const SettingsData previous = m_Data;
	const bool coarse = Input::IsKeyPress(VK_SHIFT) || Input::IsKeyPress(VK_LSHIFT) || Input::IsKeyPress(VK_RSHIFT);
	const bool fine = Input::IsKeyPress(VK_CONTROL) || Input::IsKeyPress(VK_LCONTROL) || Input::IsKeyPress(VK_RCONTROL);
	const float time_step = fine ? 0.001f : (coarse ? 0.05f : 0.01f);
	const float small_step = coarse ? 0.25f : 0.05f;

	switch (m_InspectorField)
	{
	case InspectorField::ComboStart:
		m_Data.ComboStartTime += time_step * Direction;
		break;
	case InspectorField::MinComboTime:
		m_Data.MinComboTransTime += time_step * Direction;
		break;
	case InspectorField::ComboEnd:
		if (IsDodge()) {
			m_Data.Tracks.Duration = std::clamp(m_Data.Tracks.Duration + time_step * Direction, 0.05f, 5.0f);
			m_Data.ComboEndTime = m_Data.Tracks.Duration;
			m_Data.Tracks.InvincibleStart = (std::min)(m_Data.Tracks.InvincibleStart, m_Data.Tracks.Duration);
			m_Data.Tracks.InvincibleEnd = (std::min)(m_Data.Tracks.InvincibleEnd, m_Data.Tracks.Duration);
		}
		else { m_Data.ComboEndTime += time_step * Direction; }
		break;
	case InspectorField::WindowStart:
		if (m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size())) {
			WindowParam& window = m_Data.Windows[static_cast<std::size_t>(m_SelectedWindow)];
			window.Start += time_step * Direction;
		}
		break;
	case InspectorField::WindowDuration:
		if (m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size())) {
			WindowParam& window = m_Data.Windows[static_cast<std::size_t>(m_SelectedWindow)];
			const float dur_step = (fine || window.Duration < 0.02f) ? 0.001f : time_step;
			window.Duration += dur_step * Direction;
		}
		break;
	case InspectorField::InvincibleStart:
		m_Data.Tracks.InvincibleStart += time_step * Direction;
		break;
	case InspectorField::InvincibleEnd:
		m_Data.Tracks.InvincibleEnd += time_step * Direction;
		break;
	case InspectorField::ToggleOverrideBlend:
		m_Data.OverrideBlend = !m_Data.OverrideBlend;
		break;
	case InspectorField::BlendDuration:
		m_Data.Tracks.Blend = std::clamp(m_Data.Tracks.Blend + (coarse ? 0.025f : 0.005f) * Direction, 0.001f, 0.2f);
		if (!IsDodge()) { m_Data.OverrideBlend = true; }
		break;
	case InspectorField::ToggleOverrideMotion:
		m_Data.OverrideMotion = !m_Data.OverrideMotion;
		break;
	case InspectorField::MovementDistance:
		m_Data.Tracks.Distance = std::clamp(m_Data.Tracks.Distance + (coarse ? 1.0f : 0.2f) * Direction, 0.0f, 100.0f);
		if (!IsDodge()) { m_Data.OverrideMotion = true; }
		break;
	case InspectorField::RushPhase:
		m_Data.Tracks.RushPhase = std::clamp(m_Data.Tracks.RushPhase + small_step * Direction, 0.1f, 1.0f);
		m_Data.OverrideMotion = true;
		break;
	case InspectorField::ToggleDodgeCurve:
		m_Data.Tracks.UseDodgeCurve = !m_Data.Tracks.UseDodgeCurve;
		break;
	case InspectorField::PlaybackSpeed:
		m_Data.Tracks.Speed = std::clamp(m_Data.Tracks.Speed + (coarse ? 0.5f : 0.1f) * Direction, 0.01f, 60.0f);
		break;
	case InspectorField::RightSwordRadius:
		m_Data.Sword.RightRadiusScale = std::clamp(m_Data.Sword.RightRadiusScale + small_step * Direction, 0.1f, 4.0f);
		break;
	case InspectorField::RightSwordShift:
		m_Data.Sword.RightShift = std::clamp(m_Data.Sword.RightShift + small_step * Direction, -1.0f, 1.0f);
		break;
	case InspectorField::LeftSwordRadius:
		m_Data.Sword.LeftRadiusScale = std::clamp(m_Data.Sword.LeftRadiusScale + small_step * Direction, 0.1f, 4.0f);
		break;
	case InspectorField::LeftSwordShift:
		m_Data.Sword.LeftShift = std::clamp(m_Data.Sword.LeftShift + small_step * Direction, -1.0f, 1.0f);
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

// 専用レイアウトでステート一覧・プレビュー・時間軸・インスペクターを描画する.
void ActionTimelineEditor::DrawStandalone(SpriteRenderer& Sprites, TextRenderer& Text, ID3D12Resource* pWhiteTexture) const
{
	if (!pWhiteTexture) { return; }
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12) { return; }

	std::array<TimelineTrackKind, 5> active_tracks{};
	const std::size_t active_track_count = GetActiveTimelineTracks(active_tracks);

	const DirectX::XMFLOAT2 cursor = Input::GetClientCursorPosition();
	const float screen_width = static_cast<float>(p_dx12->GetBackBufferWidth());
	const float screen_height = static_cast<float>(p_dx12->GetBackBufferHeight());
	const EditorLayout layout = MakeEditorLayout(screen_width, screen_height, active_track_count);

	// 同梱フォントを本文サイズで展開し、この画面で使う.
	[[maybe_unused]] static const int registration{ FontRegistry::Register(EDITOR_FONT_ID, "Data/Font/NotoSansJP-SemiBold.ttf",
		L"Noto Sans JP SemiBold", EDITOR_FONT_HEIGHT) };
	const int editor_font{ FontRegistry::Resolve(EDITOR_FONT_ID) };
	const int font_id{ editor_font >= 0 ? editor_font : FontLoader::GetDefaultFont() };
	const float font_height{ editor_font >= 0 ? static_cast<float>(EDITOR_FONT_HEIGHT) : 32.0f };
	const auto draw_text = [&](const char* Label, float X, float Y, float PixelHeight,
		const DirectX::XMFLOAT4& Color = EDITOR_COLOR_TEXT)
	{
		Text.DrawText2D(font_id, Label, std::round(X), std::round(Y), PixelHeight / font_height, Color);
	};
	// 字形の描画範囲を測り、中央寄せとタイムラインの収まりに使う.
	const auto measure_text = [&](const char* Label, float PixelHeight)
	{
		std::array<wchar_t, 128> wide{};
		const int count{ MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Label, -1,
			wide.data(), static_cast<int>(wide.size())) };
		const float scale{ PixelHeight / font_height };
		float cursor_x{ 0.0f };
		float left{ (std::numeric_limits<float>::max)() };
		float top{ left };
		float right{ (std::numeric_limits<float>::lowest)() };
		float bottom{ right };
		for (int i = 0; i < count - 1; ++i)
		{
			const auto* cp_glyph = FontLoader::GetGlyph(font_id, wide[i]);
			if (!cp_glyph) {
				cursor_x += scale;
				continue;
			}
			if (cp_glyph->Width > 0.0f && cp_glyph->Height > 0.0f && cp_glyph->AtlasIndex >= 0) {
				const float x{ cursor_x + cp_glyph->OffsetX * scale };
				const float y{ cp_glyph->OffsetY * scale };
				left = (std::min)(left, x);
				top = (std::min)(top, y);
				right = (std::max)(right, x + cp_glyph->Width * scale);
				bottom = (std::max)(bottom, y + cp_glyph->Height * scale);
			}
			cursor_x += (cp_glyph->AdvanceX > 0.0f ? cp_glyph->AdvanceX : 1.0f) * scale;
		}
		if (left > right) { return EditorRect{}; }
		return EditorRect{ left, top, right - left, bottom - top };
	};

	// 文字の外接矩形をボタンの中心へ合わせる. 一覧行だけ左余白を揃える.
	const auto draw_button = [&](const EditorRect& Rect, const char* Label, bool IsActive,
		bool IsEnabled = true, bool AlignLeft = false)
	{
		const bool hovered{ IsEnabled && Contains(Rect, cursor.x, cursor.y) };
		if (IsEnabled && (IsActive || hovered || !AlignLeft)) {
			const auto& fill = IsActive ? EDITOR_COLOR_SELECTED : (hovered ? EDITOR_COLOR_HOVER : EDITOR_COLOR_CONTROL);
			DrawEditorRect(Sprites, pWhiteTexture, Rect, fill);
		}

		const float pixel_height{ static_cast<float>(EDITOR_FONT_HEIGHT) };
		const EditorRect bounds{ measure_text(Label, pixel_height) };
		const float inset_x{ AlignLeft ? 6.0f : (Rect.Width - bounds.Width) * 0.5f };
		draw_text(Label, Rect.X + inset_x - bounds.X, Rect.Y + (Rect.Height - bounds.Height) * 0.5f - bounds.Y,
			pixel_height, IsEnabled ? EDITOR_COLOR_TEXT : EDITOR_COLOR_DISABLED);
	};

	// 判定窓が狭い場合は、収まるラベルだけを表示する.
	const auto fits_interval = [&](const char* Label, float Width)
	{
		const EditorRect bounds{ measure_text(Label, 15.0f) };
		return bounds.Width > 0.0f && bounds.X + bounds.Width <= Width;
	};
	const float time_max = TimeMax();
	const float visible_time = (std::max)(0.1f, time_max / m_TimelineZoom);
	const float end = IsDodge() ? m_Data.Tracks.Duration : m_Data.ComboEndTime;
	const auto time_to_x = [&layout, visible_time, this](float Time)
	{
		return layout.Chart.X + ((Time - m_TimelineScrollSeconds) / visible_time) * layout.Chart.Width;
	};

	const ActionTimelineSettings::StateDescriptor* cp_desc = CurrentStateDescriptor();
	const char* state_name = cp_desc ? AsUtf8(cp_desc->DisplayName) : "--";

	// 上部ヘッダー: 選択中のステート名、未保存状態、Undo/Redo/保存/再読込.
	DrawEditorRect(Sprites, pWhiteTexture, layout.Header, EDITOR_COLOR_BG);
	DrawEditorRect(Sprites, pWhiteTexture, {0.0f, layout.Header.Height - 1.0f, screen_width, 1.0f}, EDITOR_COLOR_EDGE);
	draw_text(TIMELINE_UTF8("ステート編集"), 18.0f, 16.0f, 16.0f, EDITOR_COLOR_MUTED);
	DrawEditorRect(Sprites, pWhiteTexture, {134.0f, 16.0f, 1.0f, 22.0f}, EDITOR_COLOR_EDGE);
	draw_text(state_name, 152.0f, 15.0f, 18.0f);
	const bool is_dirty = IsDirty();
	if (is_dirty) {
		draw_text(TIMELINE_UTF8("未保存"), layout.UndoButton.X - 65.0f, 17.0f, 15.0f, EDITOR_COLOR_AMBER);
	}
	draw_button(layout.UndoButton, TIMELINE_UTF8("戻す"), false, m_Commands.CanUndo());
#if _DEBUG
	if (m_IsPlayerModel)
	{
		draw_button({ layout.UndoButton.X - 192.0f, layout.UndoButton.Y, 114.0f, layout.UndoButton.Height },
			TIMELINE_UTF8("クリップを作る"), false, true);
	}
#endif
	draw_button(layout.RedoButton, TIMELINE_UTF8("やり直す"), false, m_Commands.CanRedo());
	draw_button(layout.SaveButton, TIMELINE_UTF8("保存"),
		is_dirty, !m_IsLoadFailed && !m_SelectedPath.empty());
	draw_button(layout.ReloadButton, TIMELINE_UTF8("再読込"), false, true);

	// 左サイドバー: プレイヤーステート一覧(対象外は編集不可の「未対応」表示).
	DrawEditorRect(Sprites, pWhiteTexture, layout.Sidebar, EDITOR_COLOR_PANEL);
	DrawEditorRect(Sprites, pWhiteTexture, {layout.SidebarWidth - 1.0f, layout.Sidebar.Y, 1.0f, layout.Sidebar.Height}, EDITOR_COLOR_EDGE);
	draw_text(TIMELINE_UTF8("ステート"), 18.0f, 60.0f, 15.0f, EDITOR_COLOR_MUTED);
	const auto descriptors = ActionTimelineSettings::GetStateDescriptors();
	for (std::size_t i = 0; i < descriptors.size(); ++i)
	{
		const EditorRect row = StateButtonRect(layout, i);
		const bool editable = descriptors[i].IsEditable();
		const bool selected = editable && descriptors[i].StateId == m_SelectedState;
		draw_button(row, AsUtf8(descriptors[i].DisplayName), selected, editable, true);
		if (selected)
		{
			DrawEditorRect(Sprites, pWhiteTexture, {row.X, row.Y, 2.0f, row.Height}, EDITOR_COLOR_CYAN);
		}
		else if (!editable)
		{
			const char* label{ TIMELINE_UTF8("未対応") };
			const EditorRect bounds{ measure_text(label, 14.0f) };
			draw_text(label, row.X + row.Width - bounds.Width - bounds.X - 14.0f,
				row.Y + (row.Height - bounds.Height) * 0.5f - bounds.Y, 14.0f, EDITOR_COLOR_DISABLED);
		}
	}
	draw_button(layout.BackButton, TIMELINE_UTF8("F1 / F3  開発へ戻る"), false, true);

	// 中央プレビュー上部バー: 採用中のクリップと基準再生倍率・実戦速度の比較表示.
	DrawEditorRect(Sprites, pWhiteTexture, layout.Preview, {0.145f, 0.150f, 0.160f, 0.28f});
	DrawEditorRect(Sprites, pWhiteTexture, {layout.Preview.X, layout.Preview.Y, layout.Preview.Width, 34.0f},
		EDITOR_COLOR_PANEL);
	draw_text(TIMELINE_UTF8("クリップ"), layout.Preview.X + 8.0f, layout.Preview.Y + 11.0f, 13.0f, EDITOR_COLOR_MUTED);
	if (IsExtendedState()) {
		draw_button(layout.PreviousClipButton, "<", false);
	}
	draw_text(m_ClipName.empty() ? "--" : m_ClipName.c_str(),
		layout.Preview.X + 98.0f, layout.Preview.Y + 9.0f, 16.0f);
	if (IsExtendedState()) {
		draw_button(layout.NextClipButton, ">", false);
	}

	std::string speed_summary{};
	if (HasStateCapability(ActionTimelineSettings::StateCapability::ComboTiming))
	{
		const float combat_base = ActionTimelineSettings::CalcCombatPlaybackSpeed(m_Data.Tracks.Speed, 0);
		const float combat_max  = ActionTimelineSettings::CalcCombatPlaybackSpeed(m_Data.Tracks.Speed, 100);
		speed_summary = TIMELINE_UTF8("基準 x") + FormatFloat(m_Data.Tracks.Speed, 2) +
			TIMELINE_UTF8(" / 実戦コンボ x") + FormatFloat(combat_base, 2) + "~" + FormatFloat(combat_max, 2);
	}
	else if (IsDodge())
	{
		speed_summary = TIMELINE_UTF8("倍率 x") + FormatFloat(m_Data.Tracks.Speed, 2) +
			(m_Data.Tracks.UseDodgeCurve ? TIMELINE_UTF8(" (回避曲線)") : TIMELINE_UTF8(" (等速)"));
	}
	if (!speed_summary.empty())
	{
		draw_text(speed_summary.c_str(), layout.Preview.X + 338.0f, layout.Preview.Y + 9.0f, 16.0f, EDITOR_COLOR_TEXT);
	}

	// 3Dプレビューとタイムラインのマウス操作を区別できるようショートカットを表示する.
	if (layout.Preview.Width >= 600.0f) {
		draw_text(TIMELINE_UTF8("Alt＋左 回転  |  中ドラッグ 移動  |  右ドラッグ 見回す  |  ホイール ズーム  |  F 注目"),
			layout.Preview.X + 18.0f, layout.Preview.Y + (m_IsClipReviewRequired ? 75.0f : 39.0f), 14.0f, EDITOR_COLOR_MUTED);
	}

	// プレビュー左下の現在姿勢・移動・判定状態サマリ.
	{
		const float dist = PreviewDistance(m_ScrubSeconds);
		std::string status_line = TIMELINE_UTF8("移動: ") + FormatFloat(dist, 2) + " m";
		DirectX::XMFLOAT4 status_color = EDITOR_COLOR_TEXT;
		if (IsDodge())
		{
			const bool inv = ActionTimelineSettings::IsInvincible(m_Data.Tracks, m_ScrubSeconds);
			status_line += inv ? TIMELINE_UTF8("   [無敵 ON]") : TIMELINE_UTF8("   [被弾可能]");
			status_color = inv ? EDITOR_COLOR_CYAN : EDITOR_COLOR_MUTED;
		}
		else if (HasStateCapability(ActionTimelineSettings::StateCapability::SwordWindows))
		{
			const bool active = std::any_of(m_Data.Windows.begin(), m_Data.Windows.end(), [this](const WindowParam& w) {
				return m_ScrubSeconds >= w.Start && m_ScrubSeconds < w.Start + w.Duration;
			});
			status_line += active ? TIMELINE_UTF8("   [剣判定 ON]") : TIMELINE_UTF8("   [剣判定 OFF]");
			if (!m_Data.OverrideMotion) { status_line += TIMELINE_UTF8(" (実戦はボス間合いで停止)"); }
			status_color = active ? EDITOR_COLOR_RED : EDITOR_COLOR_MUTED;
		}
		DrawEditorRect(Sprites, pWhiteTexture,
			{layout.Preview.X + 10.0f, layout.TimelineY - 34.0f, 430.0f, 26.0f}, {0.04f, 0.05f, 0.07f, 0.80f});
		draw_text(status_line.c_str(), layout.Preview.X + 18.0f, layout.TimelineY - 29.0f, 16.0f, status_color);
	}

	if (m_IsClipReviewRequired) {
		DrawEditorRect(Sprites, pWhiteTexture,
			{layout.Preview.X + 12.0f, layout.Preview.Y + 42.0f, layout.Preview.Width - 24.0f, 28.0f},
			{0.22f, 0.15f, 0.04f, 0.90f});
		draw_text(TIMELINE_UTF8("クリップ変更後: スクラブで姿勢と判定時刻を見直してから保存してください"),
			layout.Preview.X + 20.0f, layout.Preview.Y + 48.0f, 16.0f, EDITOR_COLOR_AMBER);
	}

	// 右インスペクター: 選択中ステートで有効な設定項目だけを表示.
	DrawEditorRect(Sprites, pWhiteTexture, layout.Inspector, EDITOR_COLOR_PANEL);
	DrawEditorRect(Sprites, pWhiteTexture, {layout.Inspector.X, layout.Inspector.Y, 1.0f, layout.Inspector.Height}, EDITOR_COLOR_EDGE);
	draw_text(TIMELINE_UTF8("設定"), layout.Inspector.X + 14.0f, layout.Inspector.Y + 14.0f, 16.0f);

	std::string window_summary{};
	if (HasStateCapability(ActionTimelineSettings::StateCapability::SwordWindows))
	{
		if (m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size())) {
			window_summary = TIMELINE_UTF8("判定窓 ") + std::to_string(m_SelectedWindow + 1) + " / " + std::to_string(m_Data.Windows.size());
		}
		else {
			window_summary = TIMELINE_UTF8("判定窓 ") + std::to_string(m_Data.Windows.size()) + TIMELINE_UTF8("件");
		}
	}
	draw_text(window_summary.c_str(), layout.Inspector.X + 14.0f, layout.Inspector.Y + 44.0f, 15.0f, EDITOR_COLOR_MUTED);

	std::array<InspectorField, 16> inspector_fields{};
	const std::size_t inspector_count = GetInspectorFields(inspector_fields);
	const std::size_t inspector_visible = static_cast<std::size_t>((std::max)(1.0f,
		std::floor((layout.Inspector.Height - 146.0f) / 46.0f)));
	const std::size_t inspector_first = static_cast<std::size_t>(std::clamp(m_InspectorScrollRows, 0,
		(std::max)(0, static_cast<int>(inspector_count) - static_cast<int>(inspector_visible))));
	const std::size_t inspector_last = (std::min)(inspector_count, inspector_first + inspector_visible);

	if (inspector_count > inspector_visible)
	{
		std::string page = std::to_string(inspector_first + 1) + "-" + std::to_string(inspector_last) +
			"/" + std::to_string(inspector_count);
		draw_text(page.c_str(), layout.Inspector.X + layout.Inspector.Width - 68.0f,
			layout.Inspector.Y + 16.0f, 15.0f, EDITOR_COLOR_MUTED);
	}

	for (std::size_t i = inspector_first; i < inspector_last; ++i)
	{
		const EditorRect row = InspectorRowRect(layout, i - inspector_first);
		const InspectorField field = inspector_fields[i];
		const bool selected = field == m_InspectorField;
		if (selected) {
			DrawEditorRect(Sprites, pWhiteTexture, row, EDITOR_COLOR_SELECTED);
			DrawEditorRect(Sprites, pWhiteTexture, {row.X, row.Y, 2.0f, row.Height}, EDITOR_COLOR_CYAN);
		}
		DrawEditorRect(Sprites, pWhiteTexture, {row.X, row.Y + row.Height, row.Width, 1.0f}, EDITOR_COLOR_EDGE);
		draw_text(GetInspectorLabel(field), row.X + 8.0f, row.Y + 4.0f, 15.0f,
			selected ? EDITOR_COLOR_TEXT : EDITOR_COLOR_MUTED);
		draw_text(FormatInspectorValue(field).c_str(), row.X + 8.0f, row.Y + 19.0f,
			17.0f, EDITOR_COLOR_TEXT);
		if (IsToggleInspectorField(field))
		{
			draw_button(InspectorToggleRect(row), TIMELINE_UTF8("切替"), false);
		}
		else
		{
			draw_button(InspectorMinusRect(row), "-", false);
			draw_button(InspectorPlusRect(row), "+", false);
		}
	}

	if (m_IsSaveFailed) {
		draw_text(TIMELINE_UTF8("保存に失敗しました"), layout.Inspector.X + 14.0f,
			layout.Inspector.Y + layout.Inspector.Height - 40.0f, 15.0f, EDITOR_COLOR_RED);
	}
	if (m_IsLoadFailed) {
		draw_text(TIMELINE_UTF8("読込失敗: 原本保護のため保存無効"), layout.Inspector.X + 14.0f,
			layout.Inspector.Y + layout.Inspector.Height - 20.0f, 15.0f, EDITOR_COLOR_RED);
	}

	// 下部タイムライン(時間軸): 有効なトラック行だけを表示.
	const bool has_sword_windows = HasStateCapability(ActionTimelineSettings::StateCapability::SwordWindows);
	DrawEditorRect(Sprites, pWhiteTexture, layout.Timeline, EDITOR_COLOR_BG);
	DrawEditorRect(Sprites, pWhiteTexture, {0.0f, layout.Timeline.Y, screen_width, 1.0f}, EDITOR_COLOR_EDGE);
	draw_button(layout.PreviousFrameButton, "<<", false);
	draw_button(layout.PlayButton,
		m_IsPlaying ? TIMELINE_UTF8("一時停止") : TIMELINE_UTF8("再生"), m_IsPlaying);
	draw_button(layout.NextFrameButton, ">>", false);
	if (has_sword_windows)
	{
		draw_button(layout.AddWindowButton, TIMELINE_UTF8("＋ 判定窓"), false);
		draw_button(layout.DeleteWindowButton, TIMELINE_UTF8("窓を削除"), false,
			m_SelectedWindow >= 0 && m_SelectedWindow < static_cast<int>(m_Data.Windows.size()));
	}
	draw_button(layout.SnapButton,
		m_IsSnapEnabled ? TIMELINE_UTF8("吸着 ON") : TIMELINE_UTF8("吸着 OFF"), m_IsSnapEnabled);
	draw_button(layout.ZoomOutButton, "-", false);
	draw_button(layout.ZoomInButton, "+", false);
	draw_button(layout.ZoomFitButton, TIMELINE_UTF8("全体表示"), false);

	const std::string time_readout = FormatFloat(m_ScrubSeconds, 3) + " s / " + FormatFloat(end, 3) +
		" s";
	draw_text(time_readout.c_str(), 654.0f, layout.TimelineY + 12.0f, 16.0f, EDITOR_COLOR_TEXT);

	DrawEditorRect(Sprites, pWhiteTexture, layout.Ruler, EDITOR_COLOR_PANEL);
	DrawEditorRect(Sprites, pWhiteTexture, layout.Chart, EDITOR_COLOR_BG);
	draw_text(TIMELINE_UTF8("トラック"), 18.0f, layout.Ruler.Y + 7.0f, 15.0f, EDITOR_COLOR_MUTED);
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
		const float tick_top{ layout.Chart.Y - (major ? 6.0f : 3.0f) };
		DrawEditorRect(Sprites, pWhiteTexture, {x, tick_top, 1.0f, layout.Chart.Y + layout.Chart.Height - tick_top},
			major ? EDITOR_COLOR_EDGE : DirectX::XMFLOAT4{0.154f, 0.161f, 0.172f, 1.0f});
		if (major && x >= layout.Chart.X - 2.0f && x <= layout.Chart.X + layout.Chart.Width - 46.0f) {
			draw_text(FormatFloat(tick, 2).c_str(), x + 4.0f, layout.Ruler.Y + 5.0f, 15.0f, EDITOR_COLOR_MUTED);
		}
	}

	const auto draw_interval = [&](std::size_t Row, float Start, float Finish,
		const DirectX::XMFLOAT4& Color, bool Selected, const char* Label, const char* ShortLabel = nullptr)
	{
		if (Row >= active_track_count || Finish < m_TimelineScrollSeconds || Start > m_TimelineScrollSeconds + visible_time) { return; }
		const EditorRect track = layout.TrackRows[Row];
		const float x0 = std::clamp(time_to_x(Start), layout.Chart.X, layout.Chart.X + layout.Chart.Width);
		const float x1 = std::clamp(time_to_x(Finish), layout.Chart.X, layout.Chart.X + layout.Chart.Width);
		const float width = (std::max)(5.0f, x1 - x0);
		const EditorRect block{x0, track.Y + 5.0f, width, (std::max)(18.0f, track.Height - 10.0f)};
		// 編集区間の色は帯に留め、選択中の区間と左右の端を示す.
		const float tint{ Selected ? 0.66f : 0.49f };
		DrawEditorRect(Sprites, pWhiteTexture, block, {Color.x * tint, Color.y * tint, Color.z * tint, 1.0f});
		DrawEditorRect(Sprites, pWhiteTexture, {block.X, block.Y, 2.0f, block.Height}, Color);
		DrawEditorRect(Sprites, pWhiteTexture, {block.X + block.Width - 1.0f, block.Y, 1.0f, block.Height}, Color);
		const float text_width{ block.Width - 12.0f };
		if (Label && text_width > 0.0f)
		{
			const char* p_label = fits_interval(Label, text_width) ? Label : ShortLabel;
			if (p_label && (p_label == Label || fits_interval(p_label, text_width))) {
				draw_text(p_label, block.X + 6.0f, block.Y + 2.0f, 15.0f);
			}
		}
		if (Selected) {
			DrawEditorRect(Sprites, pWhiteTexture, {block.X, block.Y, block.Width, 1.5f}, EDITOR_COLOR_TEXT);
			DrawEditorRect(Sprites, pWhiteTexture, {block.X, block.Y + block.Height - 1.5f, block.Width, 1.5f}, EDITOR_COLOR_TEXT);
		}
	};

	for (std::size_t row = 0; row < active_track_count; ++row)
	{
		const EditorRect track = layout.TrackRows[row];
		const TimelineTrackKind kind = active_tracks[row];
		const char* track_label = "";
		switch (kind)
		{
		case TimelineTrackKind::Animation:
			track_label = TIMELINE_UTF8("アニメーション");
			break;
		case TimelineTrackKind::Motion:
			track_label = IsDodge() ? TIMELINE_UTF8("回避移動") : TIMELINE_UTF8("踏み込み移動");
			break;
		case TimelineTrackKind::SwordWindows:
			track_label = TIMELINE_UTF8("攻撃判定");
			break;
		case TimelineTrackKind::ComboTiming:
			track_label = TIMELINE_UTF8("コンボ受付・遷移");
			break;
		case TimelineTrackKind::Invincibility:
			track_label = TIMELINE_UTF8("無敵区間");
			break;
		}

		DrawEditorRect(Sprites, pWhiteTexture, {track.X, track.Y, EDITOR_TRACK_LABEL_WIDTH, track.Height}, EDITOR_COLOR_PANEL);
		DrawEditorRect(Sprites, pWhiteTexture, {EDITOR_TRACK_LABEL_WIDTH - 1.0f, track.Y, 1.0f, track.Height}, EDITOR_COLOR_EDGE);
		draw_text(track_label, 18.0f, track.Y + (track.Height - 24.0f) * 0.5f, 15.0f);
		DrawEditorRect(Sprites, pWhiteTexture, {track.X, track.Y + track.Height - 1.0f, track.Width, 1.0f}, EDITOR_COLOR_EDGE);

		if (kind == TimelineTrackKind::Animation)
		{
			const float blend = (IsDodge() || m_Data.OverrideBlend) ? (std::min)(m_Data.Tracks.Blend, end) : 0.0f;
			draw_interval(row, 0.0f, end, EDITOR_COLOR_BLUE, false, blend > 0.0f ? nullptr : m_ClipName.c_str());
			if (blend > 0.0f)
			{
				draw_interval(row, 0.0f, blend, {0.35f, 0.72f, 0.95f, 0.55f}, false, "BLEND");
				const float clip_label_x = (std::max)(layout.Chart.X + 6.0f, time_to_x(blend) + 8.0f);
				if (fits_interval(m_ClipName.c_str(), (std::min)(time_to_x(end), layout.Chart.X + layout.Chart.Width) - clip_label_x - 6.0f))
				{
					draw_text(m_ClipName.c_str(), clip_label_x, track.Y + 7.0f, 15.0f);
				}
			}
		}
		else if (kind == TimelineTrackKind::Motion)
		{
			const auto& tuning = CombatTuning::Get();
			const float phase = IsDodge() ? 1.0f : (m_Data.OverrideMotion ? m_Data.Tracks.RushPhase : tuning.ComboRushPhaseRatio);
			const float motion_end = end * std::clamp(phase, 0.1f, 1.0f);
			std::string motion_label = FormatFloat(PreviewDistance(end), 2) + " m";
			if (IsDodge()) { motion_label += m_Data.Tracks.UseDodgeCurve ? TIMELINE_UTF8(" (曲線)") : TIMELINE_UTF8(" (等速)"); }
			else if (!m_Data.OverrideMotion) { motion_label += TIMELINE_UTF8(" (既定:ボス間合い)"); }
			draw_interval(row, 0.0f, motion_end, {0.515f, 0.488f, 0.622f, 1.0f},
				m_InspectorField == InspectorField::MovementDistance || m_InspectorField == InspectorField::RushPhase,
				motion_label.c_str());
		}
		else if (kind == TimelineTrackKind::SwordWindows)
		{
			for (std::size_t i = 0; i < m_Data.Windows.size(); ++i)
			{
				char label[32]{};
				char short_label[16]{};
				sprintf_s(short_label, "HIT %02d", static_cast<int>(i + 1));
				sprintf_s(label, "HIT %02d (%.3fs)", static_cast<int>(i + 1), m_Data.Windows[i].Duration);
				draw_interval(row, m_Data.Windows[i].Start, m_Data.Windows[i].Start + m_Data.Windows[i].Duration,
					EDITOR_COLOR_GREEN, static_cast<int>(i) == m_SelectedWindow, label, short_label);
			}
		}
		else if (kind == TimelineTrackKind::ComboTiming)
		{
			draw_interval(row, m_Data.ComboStartTime, m_Data.ComboEndTime, EDITOR_COLOR_MUTED, false, TIMELINE_UTF8("コンボ受付"));
			const float min_time_x = time_to_x(m_Data.MinComboTransTime);
			if (min_time_x >= layout.Chart.X && min_time_x <= layout.Chart.X + layout.Chart.Width)
			{
				DrawEditorRect(Sprites, pWhiteTexture,
					{min_time_x - 1.5f, track.Y + 2.0f, 3.0f, track.Height - 4.0f}, EDITOR_COLOR_CYAN);
			}
		}
		else if (kind == TimelineTrackKind::Invincibility)
		{
			draw_interval(row, m_Data.Tracks.InvincibleStart, m_Data.Tracks.InvincibleEnd, EDITOR_COLOR_CYAN,
				m_InspectorField == InspectorField::InvincibleStart || m_InspectorField == InspectorField::InvincibleEnd,
				TIMELINE_UTF8("無敵"));
		}
	}

	const float playhead_x = time_to_x(m_ScrubSeconds);
	if (playhead_x >= layout.Chart.X && playhead_x <= layout.Chart.X + layout.Chart.Width) {
		const float chart_bottom = layout.TrackRows[active_track_count - 1].Y + layout.TrackRows[active_track_count - 1].Height;
		DrawEditorRect(Sprites, pWhiteTexture, {playhead_x - 1.0f, layout.Ruler.Y, 2.0f,
			chart_bottom - layout.Ruler.Y}, EDITOR_COLOR_RED);
		DrawEditorRect(Sprites, pWhiteTexture, {playhead_x - 5.0f, layout.Ruler.Y, 10.0f, 8.0f}, EDITOR_COLOR_RED);
	}

	draw_text(
		TIMELINE_UTF8("Space 再生/停止  |  ← → 1コマ  |  Ctrl+S 保存  |  Ctrl+Z/Y 戻す/やり直し  |  ホイール 拡大・項目送り  |  Ctrl+増減 1ms微調整"),
		18.0f, screen_height - 25.0f, 15.0f, EDITOR_COLOR_MUTED);

	if (m_PendingAction != PendingAction::None)
	{
		DrawEditorRect(Sprites, pWhiteTexture, {0.0f, 0.0f, screen_width, screen_height}, {0.015f, 0.02f, 0.03f, 0.78f});
		DrawEditorRect(Sprites, pWhiteTexture, layout.Dialog, EDITOR_COLOR_PANEL);
		DrawEditorRect(Sprites, pWhiteTexture, {layout.Dialog.X, layout.Dialog.Y, layout.Dialog.Width, 1.0f}, EDITOR_COLOR_EDGE);
		draw_text(TIMELINE_UTF8("未保存の変更があります"), layout.Dialog.X + 24.0f, layout.Dialog.Y + 26.0f, 20.0f);
		draw_text(TIMELINE_UTF8("変更を保存してから続けますか？"), layout.Dialog.X + 24.0f, layout.Dialog.Y + 72.0f, 17.0f, EDITOR_COLOR_MUTED);
		draw_button(layout.DialogSaveButton, TIMELINE_UTF8("保存して続行"), true);
		draw_button(layout.DialogDiscardButton, TIMELINE_UTF8("破棄して続行"), false);
		draw_button(layout.DialogCancelButton, TIMELINE_UTF8("キャンセル"), false);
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
			invincible ? DirectX::XMFLOAT3{0.18f, 0.80f, 0.88f} : DirectX::XMFLOAT3{0.20f, 0.45f, 0.95f});
	}
	else if (HasStateCapability(ActionTimelineSettings::StateCapability::SwordWindows))
	{
		const bool active = std::any_of(m_Data.Windows.begin(), m_Data.Windows.end(), [this](const WindowParam& window) {
			return m_ScrubSeconds >= window.Start && m_ScrubSeconds < window.Start + window.Duration;
		});
		const auto world = DirectX::XMMatrixScaling(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE) *
			DirectX::XMMatrixRotationY(DirectX::XM_PIDIV2) * DirectX::XMMatrixTranslation(x, 0.0f, 0.0f);
		const auto draw_weapon = [&](const char* Bone, const DirectX::XMFLOAT3& Start,
			const DirectX::XMFLOAT3& End, float Radius, float RadiusScale, float Shift,
			const DirectX::XMFLOAT3& InactiveColor)
		{
			struct Segment { DirectX::XMFLOAT3 Start, End; float Radius; };
			Segment segment{{}, {}, Radius * PLAYER_SCALE};
			if (!Actor.TryGetBoneModelSegment(Bone, Start, End, segment.Start, segment.End)) { return; }
			ActionTimelineSettings::AdjustSword(segment, RadiusScale, Shift);
			for (auto* p_point : {&segment.Start, &segment.End}) {
				DirectX::XMStoreFloat3(p_point, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(p_point), world));
			}
			p_renderer->RegisterCapsule(segment.Start, segment.End, segment.Radius,
				active ? DirectX::XMFLOAT3{1.0f, 0.20f, 0.12f} : InactiveColor);
		};
		draw_weapon("player_Hand_R", ActionTimelineSettings::PLAYER_RIGHT_START,
			ActionTimelineSettings::PLAYER_RIGHT_END, ActionTimelineSettings::PLAYER_RIGHT_RADIUS,
			m_Data.Sword.RightRadiusScale, m_Data.Sword.RightShift, {0.55f, 0.50f, 0.45f});
		draw_weapon("player_Hand_L", ActionTimelineSettings::PLAYER_LEFT_START,
			ActionTimelineSettings::PLAYER_LEFT_END, ActionTimelineSettings::PLAYER_LEFT_RADIUS,
			m_Data.Sword.LeftRadiusScale, m_Data.Sword.LeftShift, {0.42f, 0.50f, 0.58f});
	}
	p_renderer->Draw();
#else
	(void)Actor;
#endif
}

// 編集データを差し替える.
void ActionTimelineEditor::ApplySettings(const SettingsData& Data)
{
	if (&Data == &m_Data) { return; }

	SettingsData copied{ Data };
	m_Data = std::move(copied);
	m_ClipName = m_Data.Tracks.Clip;
}

// アクションのファイル一覧を更新する.
bool ActionTimelineEditor::ScanFiles()
{
	std::vector<std::string> keys{};
	for (const auto& descriptor : ActionTimelineSettings::GetStateDescriptors())
	{
		if (descriptor.IsEditable())
		{
			keys.emplace_back(descriptor.SelectionKey);
		}
	}
	m_FileNames = std::move(keys);
	return !m_FileNames.empty();
}

// 保存済みの値から変更されているか確認する.
bool ActionTimelineEditor::IsDirty() const
{
	return !SettingsEquals(m_Data, m_SavedData) || m_ClipName != m_SavedClipName;
}

// 現在選択中のステート定義を返す.
const ActionTimelineSettings::StateDescriptor* ActionTimelineEditor::CurrentStateDescriptor() const noexcept
{
	if (const auto* cp_by_id = ActionTimelineSettings::FindStateDescriptor(m_SelectedState))
	{
		if (!m_SelectedPath.empty())
		{
			const auto* cp_by_path = ActionTimelineSettings::FindStateDescriptorByPath(m_SelectedPath);
			if (cp_by_path && cp_by_path->StateId != cp_by_id->StateId) { return cp_by_path; }
		}
		return cp_by_id;
	}
	if (!m_SelectedPath.empty()) { return ActionTimelineSettings::FindStateDescriptorByPath(m_SelectedPath); }
	if (!m_SelectedFile.empty()) { return ActionTimelineSettings::FindStateDescriptorByPath(m_SelectedFile); }
	return nullptr;
}

// 指定された編集能力を現在のステートが持つか.
bool ActionTimelineEditor::HasStateCapability(ActionTimelineSettings::StateCapability Capability) const noexcept
{
	const auto* cp_desc = CurrentStateDescriptor();
	return cp_desc != nullptr && cp_desc->HasCapability(Capability);
}

// 選択中のステート設定を読み込む.
bool ActionTimelineEditor::LoadSelected(MmdlActor* pActor)
{
	const ActionTimelineSettings::StateDescriptor* cp_desc = CurrentStateDescriptor();
	if (!cp_desc || !cp_desc->IsEditable() || cp_desc->SettingsPath[0] == '\0') { return false; }

	const std::filesystem::path path{ cp_desc->SettingsPath };
	const bool is_dodge = cp_desc->HasCapability(ActionTimelineSettings::StateCapability::DodgeMotion);

	std::error_code fs_error{};
	const bool exists = std::filesystem::exists(path, fs_error);
	if (fs_error) { return false; }

	nlohmann::json data{};
	if (exists)
	{
		data = ActionTimelineSettings::Read(path);
		// 既存ファイルが破損している場合は既定値で上書きしないよう読み込み失敗にする.
		if (!data.is_object()) { return false; }
	}
	else if (!is_dodge)
	{
		// 通常攻撃の設定ファイルは必須とする.
		return false;
	}

	SettingsData loaded{};
	try {
		if (is_dodge) {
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
					loaded.Windows.push_back({
						window.value("start", 0.0f),
						window.value("duration", 0.1f)
					});
				}
			}
			const auto& tuning = CombatTuning::Get();
			using ActionTimelineSettings::Number;
			loaded.Tracks.Clip      = data.value("AnimationClip", std::string{cp_desc->DefaultClip});
			if (loaded.Tracks.Clip.empty()) { loaded.Tracks.Clip = cp_desc->DefaultClip; }
			loaded.Tracks.Speed     = Number(data, "AnimationSpeed", 1.0f, 0.01f, 60.0f);
			loaded.Tracks.Blend     = Number(data, "EntryBlend", 0.2f, 0.001f, 0.2f);
			loaded.Tracks.Distance  = Number(data, "RushDistance", tuning.ComboRushDistance, 0.0f, 100.0f);
			loaded.Tracks.RushPhase = Number(data, "RushPhase", tuning.ComboRushPhaseRatio, 0.1f, 1.0f);
			loaded.OverrideMotion   = data.contains("RushDistance") || data.contains("RushPhase");
			loaded.OverrideBlend    = data.contains("EntryBlend");
			loaded.Sword            = ActionTimelineSettings::ReadSwordConfig(data);
			ClampSettings(loaded);
		}
	}
	catch (const nlohmann::json::exception&) { return false; }

	if (pActor && m_IsPreviewing && m_IsPlayerModel) {
		pActor->SetWorldMatrix(DirectX::XMMatrixScaling(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE) *
			DirectX::XMMatrixRotationY(DirectX::XM_PIDIV2));
	}
	m_SelectedState       = cp_desc->StateId;
	m_SelectedFile        = cp_desc->SelectionKey;
	m_SelectedPath        = path;
	m_Data                = std::move(loaded);
	m_SelectedWindow      = -1;
	m_InspectorScrollRows = 0;
	m_InspectorField      = is_dodge ? InspectorField::InvincibleStart : InspectorField::PlaybackSpeed;
	m_ScrubSeconds        = 0.0f;
	m_DragMode            = DragMode::None;
	m_DragMoved           = false;
	m_DragWindow          = -1;
	m_ClipName            = m_Data.Tracks.Clip;
	m_SavedData           = m_Data;
	m_SavedClipName       = m_ClipName;
	m_IsPreviewing        = false;
	m_IsPlaying           = false;
	m_IsClipReviewRequired = false;
	m_Commands.Clear();

	if (pActor && !m_ClipName.empty())
	{
		pActor->PlayAnimation(m_ClipName);
	}
	return true;
}

// 選択中のステート設定を保存する(読み込み不能時や破損原本は上書きしない).
bool ActionTimelineEditor::SaveSelected()
{
	if (m_IsLoadFailed || m_SelectedPath.empty()) { return false; }

	if (IsDodge())
	{
		std::error_code fs_error{};
		const bool exists = std::filesystem::exists(m_SelectedPath, fs_error);
		if (fs_error) { return false; }

		nlohmann::json out = nlohmann::json::object();
		if (exists)
		{
			out = ActionTimelineSettings::Read(m_SelectedPath);
			if (!out.is_object()) { return false; }
		}

		const auto& tracks = m_Data.Tracks;
		const std::string clip_to_save = m_ClipName.empty() ? tracks.Clip : m_ClipName;
		out.update(nlohmann::json{
			{"AnimationClip", clip_to_save},
			{"AnimationSpeed", tracks.Speed},
			{"EntryBlend", tracks.Blend},
			{"Distance", tracks.Distance},
			{"Duration", tracks.Duration},
			{"InvincibleStart", tracks.InvincibleStart},
			{"InvincibleEnd", tracks.InvincibleEnd},
			{"UseDodgeCurve", tracks.UseDodgeCurve}
		});
		const bool saved = FileManager::JsonSave(m_SelectedPath, out);
		if (saved) {
			m_Data.Tracks.Clip = clip_to_save;
			m_ClipName = clip_to_save;
			m_SavedData = m_Data;
			m_SavedClipName = m_ClipName;
		}
		return saved;
	}

	// 保存用の値を補正する(0.001秒窓はそのまま保持される).
	SettingsData saved = m_Data;
	ClampSettings(saved);

	// 編集対象外の既存キーを保持するため原本を読み込む(読めない場合は上書きしない).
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
		const std::string clip_to_save = m_ClipName.empty() ? saved.Tracks.Clip : m_ClipName;
		if (!clip_to_save.empty()) { out["AnimationClip"] = clip_to_save; }
		if (saved.Tracks.Speed > 0.0f && (out.contains("AnimationSpeed") || saved.Tracks.Speed != m_SavedData.Tracks.Speed))
		{
			out["AnimationSpeed"] = saved.Tracks.Speed;
		}
		if (saved.OverrideBlend) { out["EntryBlend"] = saved.Tracks.Blend; }
		else { out.erase("EntryBlend"); }

		if (saved.OverrideMotion) {
			out["RushDistance"] = saved.Tracks.Distance;
			out["RushPhase"]    = saved.Tracks.RushPhase;
		}
		else {
			out.erase("RushDistance");
			out.erase("RushPhase");
		}
		ActionTimelineSettings::WriteSwordConfig(out, saved.Sword);
		saved.Tracks.Clip = clip_to_save;
	}

	if (!FileManager::JsonSave(m_SelectedPath, out)) { return false; }
	m_Data = std::move(saved);
	m_ClipName = m_Data.Tracks.Clip;
	m_SavedData = m_Data;
	m_SavedClipName = m_ClipName;
	return true;
}

// 対応する既定クリップ名を取得する.
const char* ActionTimelineEditor::FindClipName() const
{
	const auto* cp_desc = CurrentStateDescriptor();
	return cp_desc ? cp_desc->DefaultClip : "";
}

// 再生位置をアクターの姿勢と移動へ反映する.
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
		const float clip_seconds = (std::min)(m_ScrubSeconds * m_Data.Tracks.Speed, Actor.GetCurrentAnimationDurationSeconds());
		Actor.SetCurrentFrame(clip_seconds * 30.0f);
		const float distance = PreviewDistance(m_ScrubSeconds);
		Actor.SetWorldMatrix(DirectX::XMMatrixScaling(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE) *
			DirectX::XMMatrixRotationY(DirectX::XM_PIDIV2) * DirectX::XMMatrixTranslation(distance, 0.0f, 0.0f));
		m_IsPreviewing = true;
		return;
	}
	if (!m_ClipName.empty() && Actor.GetCurrentClipIndex() < 0)
	{
		Actor.PlayAnimation(m_ClipName);
	}
	Actor.SetCurrentFrame(m_ScrubSeconds * 30.0f);
}

// 選択中のステートに対応したトラックを表示する(ImGui補助画面用).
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
	if (HasStateCapability(ActionTimelineSettings::StateCapability::ComboTiming))
	{
		const float c_min = ActionTimelineSettings::CalcCombatPlaybackSpeed(tracks.Speed, 0);
		const float c_max = ActionTimelineSettings::CalcCombatPlaybackSpeed(tracks.Speed, 100);
		ImGui::Text(IMGUI_JP("戦闘中の再生速度(コンボ補正込み): %.2f 〜 %.2f"),
			static_cast<double>(c_min), static_cast<double>(c_max));
	}
	if (!IsDodge()) { ImGui::Checkbox(IMGUI_JP("入口ブレンドを上書き"), &m_Data.OverrideBlend); }
	if (IsDodge() || m_Data.OverrideBlend) {
		ImGui::SliderFloat(IMGUI_JP("入口ブレンド（秒）"), &tracks.Blend, 0.001f, 0.2f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
	}
	if (!IsDodge()) { ImGui::Checkbox(IMGUI_JP("踏み込みを個別設定"), &m_Data.OverrideMotion); }
	if (IsDodge() || m_Data.OverrideMotion) {
		ImGui::SliderFloat(IMGUI_JP("本体移動距離（0で移動なし）"), &tracks.Distance, 0.0f, 25.0f,
			"%.2f", ImGuiSliderFlags_AlwaysClamp);
	}
	if (IsDodge())
	{
		const float old_duration = tracks.Duration;
		ImGui::SliderFloat(IMGUI_JP("回避継続時間（秒）"), &tracks.Duration, 0.05f, 5.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
		if (old_duration != tracks.Duration) {
			tracks.InvincibleStart = (std::min)(tracks.InvincibleStart, tracks.Duration);
			tracks.InvincibleEnd = (std::min)(tracks.InvincibleEnd, tracks.Duration);
			m_Data.ComboEndTime = tracks.Duration;
		}
		ImGui::Checkbox(IMGUI_JP("既存の回避曲線（オフで等速）"), &tracks.UseDodgeCurve);
		ImGui::SliderFloat(IMGUI_JP("無敵開始（秒）"), &tracks.InvincibleStart, 0.0f, tracks.Duration,
			"%.3f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SliderFloat(IMGUI_JP("無敵終了（秒）"), &tracks.InvincibleEnd, tracks.InvincibleStart, tracks.Duration,
			"%.3f", ImGuiSliderFlags_AlwaysClamp);
		tracks.InvincibleEnd = (std::max)(tracks.InvincibleStart, tracks.InvincibleEnd);
	}
	else
	{
		if (m_Data.OverrideMotion) {
			ImGui::SliderFloat(IMGUI_JP("踏み込む区間の割合"), &tracks.RushPhase, 0.1f, 1.0f,
				"%.2f", ImGuiSliderFlags_AlwaysClamp);
		}
		ImGui::SliderFloat(IMGUI_JP("右剣 判定半径倍率"), &m_Data.Sword.RightRadiusScale, 0.1f, 4.0f,
			"%.2f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SliderFloat(IMGUI_JP("右剣 判定位置オフセット"), &m_Data.Sword.RightShift, -1.0f, 1.0f,
			"%.2f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SliderFloat(IMGUI_JP("左剣 判定半径倍率"), &m_Data.Sword.LeftRadiusScale, 0.1f, 4.0f,
			"%.2f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SliderFloat(IMGUI_JP("左剣 判定位置オフセット"), &m_Data.Sword.LeftShift, -1.0f, 1.0f,
			"%.2f", ImGuiSliderFlags_AlwaysClamp);
	}
	if (m_IsClipReviewRequired) {
		ImGuiManager::Text("クリップ変更後も判定時刻はそのままです。保存前に確認してください.");
	}

	const float end = IsDodge() ? tracks.Duration : m_Data.ComboEndTime;
	if (ImGui::Button(m_IsPlaying ? IMGUI_JP("一時停止") : IMGUI_JP("再生"))) {
		m_IsPlaying = !m_IsPlaying;
		if (m_IsPlaying) {
			if (m_ScrubSeconds >= end) { m_ScrubSeconds = 0.0f; }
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
	if (ImGui::Button(IMGUI_JP("前1コマ"))) { SetScrubSeconds(m_ScrubSeconds - EDITOR_FRAME_SECONDS, Actor); }
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("次1コマ"))) { SetScrubSeconds(m_ScrubSeconds + EDITOR_FRAME_SECONDS, Actor); }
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
		const float width = (std::max)(1.0f, ImGui::GetContentRegionAvail().x);
		ImGui::InvisibleButton("##dodge-invincibility", ImVec2(width, 16.0f));
		if (ImGui::IsItemActive() && ImGui::IsMouseDown(0)) {
			SetScrubSeconds(tracks.Duration * std::clamp((ImGui::GetIO().MousePos.x - origin.x) / width, 0.0f, 1.0f), Actor);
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
	ImGui::Text(IMGUI_JP("本体移動: %.2f m（障害物なし）"), static_cast<double>(PreviewDistance(m_ScrubSeconds)));
	if (!IsDodge() && !m_Data.OverrideMotion) {
		ImGuiManager::Text("既定の攻撃はボスまでの距離で踏み込みます。表示は戦闘設定の距離を使った参考値です.");
	}
}

// 通常回避を選択中か.
bool ActionTimelineEditor::IsDodge() const noexcept
{
	return HasStateCapability(ActionTimelineSettings::StateCapability::DodgeMotion);
}

// ステート編集に対応するアクションか.
bool ActionTimelineEditor::IsExtendedState() const noexcept
{
	const auto* cp_desc = CurrentStateDescriptor();
	return cp_desc != nullptr && cp_desc->IsEditable();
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

// タイムラインを描画する(ImGui補助画面用).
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

	draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + BAR_HEIGHT), IM_COL32(38, 38, 38, 255), 3.0f);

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

	const auto draw_marker = [&](float time, ImU32 color) {
		const float x = time_to_x(time);
		draw->AddLine(ImVec2(x, origin.y), ImVec2(x, origin.y + BAR_HEIGHT), color, 2.0f);
	};
	draw_marker(m_Data.ComboStartTime,    IM_COL32(235, 210, 70, 255));
	draw_marker(m_Data.MinComboTransTime, IM_COL32(80, 200, 240, 255));

	for (size_t i = 0; i < m_Data.Windows.size(); ++i)
	{
		const WindowParam& window = m_Data.Windows[i];
		const float x0 = time_to_x(window.Start);
		const float x1 = (std::max)(x0 + 4.0f, time_to_x(window.Start + window.Duration));
		const bool is_selected = (static_cast<int>(i) == m_SelectedWindow);

		draw->AddRectFilled(ImVec2(x0, origin.y), ImVec2(x1, origin.y + BAR_HEIGHT),
			is_selected ? IM_COL32(110, 230, 140, 130) : IM_COL32(80, 190, 120, 80));
		draw->AddRect(ImVec2(x0, origin.y), ImVec2(x1, origin.y + BAR_HEIGHT),
			is_selected ? IM_COL32(240, 240, 160, 255) : IM_COL32(80, 190, 120, 255));
		draw->AddRectFilled(ImVec2(x1 - 3.0f, origin.y), ImVec2(x1 + 3.0f, origin.y + BAR_HEIGHT), IM_COL32(220, 220, 220, 200));
	}

	{
		const float x = time_to_x(m_ScrubSeconds);
		draw->AddLine(ImVec2(x, origin.y), ImVec2(x, origin.y + BAR_HEIGHT), IM_COL32(255, 110, 70, 255), 2.0f);
	}
	draw->AddRect(ImVec2(origin.x, origin.y), ImVec2(origin.x + width, origin.y + BAR_HEIGHT), IM_COL32(120, 120, 120, 255));

	ImGui::Text(IMGUI_JP("確認時刻: %.3f 秒"), static_cast<double>(m_ScrubSeconds));

	if (is_hovered && ImGui::IsMouseClicked(0))
	{
		const float t = x_to_time(io.MousePos.x);
		m_DragMode   = DragMode::Scrub;
		m_DragWindow = -1;

		for (size_t i = 0; i < m_Data.Windows.size(); ++i)
		{
			const WindowParam& window = m_Data.Windows[i];
			const float start_x = time_to_x(window.Start);
			const float end_x   = time_to_x(window.Start + window.Duration);
			if ((end_x - start_x) > HANDLE_GRAB_PX && std::abs(io.MousePos.x - end_x) <= HANDLE_GRAB_PX)
			{
				m_DragMode   = DragMode::ResizeWindow;
				m_DragWindow = static_cast<int>(i);
				m_SelectedWindow = static_cast<int>(i);
				break;
			}
			if (io.MousePos.x >= start_x && io.MousePos.x <= (std::max)(start_x + 4.0f, end_x))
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

	if (ImGui::IsMouseDown(0) && m_DragMode != DragMode::None && is_hovered)
	{
		constexpr float MIN_DURATION = ActionTimelineSettings::MIN_COLLIDER_WINDOW_DURATION;
		const float t = std::clamp(x_to_time(io.MousePos.x), 0.0f, time_max);

		switch (m_DragMode)
		{
		case DragMode::Scrub:
			SetScrubSeconds(t, Actor);
			break;
		case DragMode::ResizeWindow:
			if (m_DragWindow >= 0 && m_DragWindow < static_cast<int>(m_Data.Windows.size()))
			{
				WindowParam& window = m_Data.Windows[static_cast<size_t>(m_DragWindow)];
				window.Duration = std::clamp(t - window.Start, MIN_DURATION, time_max);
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
			m_Data.ComboStartTime = (std::min)(t, m_Data.ComboEndTime);
			break;
		case DragMode::MoveMinTrans:
			m_Data.MinComboTransTime = (std::min)(t, m_Data.ComboEndTime);
			break;
		default:
			break;
		}
	}
	else
	{
		CommitDrag();
	}
}

// ドラッグ確定: 開始時と値が変わっていればUndo履歴へ積む(スクラブは履歴対象外).
void ActionTimelineEditor::CommitDrag()
{
	if (m_DragMode == DragMode::None || m_DragMode == DragMode::Scrub ||
	    SettingsEquals(m_DragStartSnapshot, m_Data))
	{
		m_DragMode = DragMode::None;
		m_DragMoved = false;
		return;
	}

	const char* p_label = "edit";
	switch (m_DragMode)
	{
	case DragMode::MoveWindow:             p_label = "区間移動"; break;
	case DragMode::ResizeWindowStart:      p_label = "区間開始変更"; break;
	case DragMode::ResizeWindow:           p_label = "区間長変更"; break;
	case DragMode::MoveComboStart:         p_label = "コンボ受付開始移動"; break;
	case DragMode::MoveComboEnd:           p_label = "アクション終了変更"; break;
	case DragMode::MoveMinTrans:           p_label = "最低遷移時刻移動"; break;
	case DragMode::MoveInvincibilityStart: p_label = "無敵開始変更"; break;
	case DragMode::MoveInvincibilityEnd:   p_label = "無敵終了変更"; break;
	case DragMode::MoveRushPhase:          p_label = "踏み込み割合変更"; break;
	default: break;
	}

	try
	{
		auto p_command = std::make_unique<TimelineStateCommand>(this, m_DragStartSnapshot, m_Data, p_label);
		m_Commands.Execute(std::move(p_command));
	}
	catch (...)
	{
		m_Data = std::move(m_DragStartSnapshot);
		m_DragMode = DragMode::None;
		m_DragMoved = false;
		throw;
	}

	m_DragMode = DragMode::None;
	m_DragMoved = false;
}

// 表示範囲を取得する.
float ActionTimelineEditor::TimeMax() const
{
	const float end = IsDodge() ? m_Data.Tracks.Duration : m_Data.ComboEndTime;
	float latest = end;
	for (const WindowParam& window : m_Data.Windows)
	{
		latest = (std::max)(latest, window.Start + window.Duration);
	}
	return (std::max)(latest * TIMELINE_PAD_RATE, 0.1f);
}
