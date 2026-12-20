#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "EditorFramework/EditorCommandStack.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/ActionTimelineSettings.h"

class CameraBase;
class DirectX12;
class MmdlActor;
class SpriteRenderer;
class TextRenderer;
struct ID3D12Resource;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : ステートの再生・本体移動・判定を編集する.
**********************************************************************************/

class ActionTimelineEditor final
{
public:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : 攻撃判定区間の編集用データ.
	**********************************************************************************/
	struct WindowParam final
	{
		float Start    = 0.0f; // 判定開始時刻(秒).
		float Duration = 0.1f; // 判定時間(秒).

		bool operator==(const WindowParam& Other) const noexcept { return Start == Other.Start && Duration == Other.Duration; }
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : ステート1件分の編集用データ.
	**********************************************************************************/
	struct SettingsData final
	{
		SettingsData()
			: ComboStartTime	{ 0.0f }
			, MinComboTransTime	{ 0.0f }
			, ComboEndTime		{ 1.0f }
			, Windows			{}
			, Tracks			{}
			, Sword				{}
			, OverrideMotion	{ false }
			, OverrideBlend		{ false }
		{
		}

		float ComboStartTime;    // 次段の入力受付開始(秒).
		float MinComboTransTime; // 次段へ遷移できる最短時刻(秒).
		float ComboEndTime;      // 入力受付とアクションの終了時刻(秒).

		std::vector<WindowParam>            Windows; // 攻撃判定の区間.
		ActionTimelineSettings::Tracks      Tracks;  // 再生・移動・無敵の編集値.
		ActionTimelineSettings::SwordConfig Sword;   // 左右の剣の判定位置・半径倍率.

		bool OverrideMotion; // 個別の踏み込み設定を保存する.
		bool OverrideBlend;  // 自動ブレンドを上書きする.
	};

public:
	ActionTimelineEditor();
	~ActionTimelineEditor() = default;

	ActionTimelineEditor(const ActionTimelineEditor&) = delete;
	ActionTimelineEditor& operator=(const ActionTimelineEditor&) = delete;
	ActionTimelineEditor(ActionTimelineEditor&&) = delete;
	ActionTimelineEditor& operator=(ActionTimelineEditor&&) = delete;

	/**********************************************************
	* @brief        : タイムラインの編集画面を描画する.
	* @param[in,out]: Actor         プレビュー対象.
	* @param[in]    : IsPlayerModel ステート編集に使えるプレイヤーモデルか.
	**********************************************************/
	void Draw(MmdlActor& Actor, bool IsPlayerModel = false);

	/**********************************************************
	* @brief        : ImGuiに依存しない専用タイムライン画面を更新する.
	* @param[in,out]: Actor         プレビュー対象.
	* @param[in]    : IsPlayerModel ステート編集に使えるプレイヤーモデルか.
	**********************************************************/
	void UpdateStandalone(MmdlActor& Actor, bool IsPlayerModel = false);

	/**********************************************************
	* @brief        : プレビューのカメラを描画デバイスへ反映する.
	* @param[in,out]: Device     描画デバイス.
	* @param[in]    : BaseCamera 基準カメラ.
	**********************************************************/
	void ApplyPreviewCamera(DirectX12& Device, const CameraBase& BaseCamera) const;
#if _DEBUG
	bool IsClipAuthoring() const noexcept { return m_IsClipAuthoring; }
	void SetClipAuthoring(bool Enabled) noexcept;
	void UpdateClipAuthoringCamera();
#endif

	/**********************************************************
	* @brief     : 専用タイムライン画面を描画する.
	* @param[in] : Sprites       画面部品の描画先.
	* @param[in] : Text          文字の描画先.
	* @param[in] : pWhiteTexture 単色矩形に使う白テクスチャ.
	**********************************************************/
	void DrawStandalone(SpriteRenderer& Sprites, TextRenderer& Text, ID3D12Resource* pWhiteTexture) const;

	// 保存時点から編集されているか.
	bool IsDirty() const;

	// 本体移動と当たり判定を重ねて描画.
	void DrawPreviewOverlay(const MmdlActor& Actor) const;

	// 編集データを一括差し替える(Undo/Redoコマンドから履歴復元に使う).
	void ApplySettings(const SettingsData& Data);

	// 編集中データの取得.
	const SettingsData& GetSettings() const noexcept { return m_Data; }

	// 選択中ステートIDの取得.
	PlayerState::eID GetSelectedState() const noexcept { return m_SelectedState; }

	// スクラブ時刻の取得と設定.
	float GetScrubSeconds() const noexcept { return m_ScrubSeconds; }
	/**********************************************************
	* @brief        : スクラブ時刻を設定してプレビューへ反映する.
	* @param[in]    : Seconds 確認する時刻(秒).
	* @param[in,out]: Actor   プレビュー対象.
	**********************************************************/
	void SetScrubSeconds(float Seconds, MmdlActor& Actor);

	/**********************************************************
	* @brief        : ステート切替を要求する(未保存時は確認ダイアログを開く).
	* @param[in]    : StateId 切り替え先のステートID.
	* @param[in,out]: Actor   プレビュー対象.
	* @return       : bool    即座に切り替わった場合true、確認待ちまたは無効ならfalse.
	**********************************************************/
	bool RequestSelectState(PlayerState::eID StateId, MmdlActor& Actor);

	// 未保存確認ダイアログが表示中か.
	bool HasPendingConfirmation() const noexcept { return m_PendingAction != PendingAction::None; }

	// 未保存確認ダイアログをキャンセルする.
	void CancelPendingConfirmation() noexcept;

	// 現在の選択ステートを保存する.
	bool SaveCurrent() { m_IsSaveFailed = !SaveSelected(); return !m_IsSaveFailed; }

	// 現在の選択ステートを再読込する.
	bool ReloadCurrent(MmdlActor* pActor);

	// 右インスペクターのスクロール行を設定する.
	void SetInspectorScrollRows(int Rows) noexcept { m_InspectorScrollRows = Rows; }

	// 数値直接入力等でドラッグ編集と異なる範囲外の値になった場合、同じ制約へ
	// クランプする(戻り値=補正が発生したか. UIへ警告表示するために使う).
	static bool ClampSettings(SettingsData& Data)
	{
		bool was_clamped = false;

		const auto clamp_check = [&was_clamped](float Value, float Min, float Max) {
			if (std::isnan(Value)) {
				was_clamped = true;
				return Min;
			}
			const float clamped = std::clamp(Value, Min, Max);
			if (clamped != Value) { was_clamped = true; }
			return clamped;
		};

		// 終了時刻が最上位の上限(下限0.1秒).
		Data.ComboEndTime = clamp_check(Data.ComboEndTime, 0.1f, 3600.0f);

		// 判定区間: 3段目の0.001秒窓を壊さないようMIN_COLLIDER_WINDOW_DURATIONを下限にする.
		constexpr float MIN_DURATION = ActionTimelineSettings::MIN_COLLIDER_WINDOW_DURATION;
		for (WindowParam& window : Data.Windows)
		{
			window.Start    = clamp_check(window.Start, 0.0f, (std::max)(0.0f, Data.ComboEndTime - MIN_DURATION));
			window.Duration = clamp_check(window.Duration, MIN_DURATION,
				(std::max)(MIN_DURATION, Data.ComboEndTime - window.Start));
		}

		// コンボ時間: 受付開始 <= 最低遷移 <= 終了.
		Data.ComboStartTime    = clamp_check(Data.ComboStartTime, 0.0f, Data.ComboEndTime);
		Data.MinComboTransTime = clamp_check(Data.MinComboTransTime, Data.ComboStartTime, Data.ComboEndTime);

		return was_clamped;
	}

private:
	// タイムライン上のドラッグ操作の種別.
	enum class PreviewGesture : uint8_t
	{
		None = 0,
		Orbit,
		Pan,
		Dolly,
		Fly
	};

	enum class DragMode
	{
		None,
		Scrub,                  // バー空き部分のドラッグ(再生位置のスクラブ).
		MoveWindow,             // 区間本体のドラッグ(Start移動).
		ResizeWindowStart,      // 左端ハンドルをドラッグして開始位置を変更.
		ResizeWindow,           // 区間右端ハンドルのドラッグ(Duration変更).
		MoveComboStart,
		MoveComboEnd,
		MoveMinTrans,
		MoveInvincibilityStart,
		MoveInvincibilityEnd,
		MoveRushPhase,
	};

	// 時間軸に表示するトラック種別(ステートの能力に応じて有効な行だけを並べる).
	enum class TimelineTrackKind : uint8_t
	{
		Animation = 0,
		Motion,
		SwordWindows,
		ComboTiming,
		Invincibility,
	};

	// 右のインスペクターで編集中の項目.
	enum class InspectorField : uint8_t
	{
		WindowStart = 0,
		WindowDuration,
		PlaybackSpeed,
		ToggleOverrideBlend,
		BlendDuration,
		ToggleOverrideMotion,
		MovementDistance,
		RushPhase,
		ToggleDodgeCurve,
		ComboStart,
		MinComboTime,
		ComboEnd,
		InvincibleStart,
		InvincibleEnd,
		RightSwordRadius,
		RightSwordShift,
		LeftSwordRadius,
		LeftSwordShift,
		_MAX,
	};

	// 未保存の変更を保護する確認ダイアログの続行先.
	enum class PendingAction : uint8_t
	{
		None = 0,
		SelectState,
		Reload,
		Exit,
	};

private:
	// ステート定義一覧から編集対象の選択肢を初期化する.
	// プレビューに入ったカメラ入力を処理し、ドラッグ中は編集からマウスを分離する.
	bool UpdatePreviewNavigation(bool IsHovered);

	bool ScanFiles();

	// 選択中のステート設定を読み込む(pActorが非nullなら対応クリップを先頭から再生し直す).
	bool LoadSelected(MmdlActor* pActor);

	// 選択中のステート設定をJSONへ書き戻す.
	bool SaveSelected();

	// 現在選択中のステート定義を返す.
	const ActionTimelineSettings::StateDescriptor* CurrentStateDescriptor() const noexcept;

	// 現在選択中のステートが指定の編集能力を持つか.
	bool HasStateCapability(ActionTimelineSettings::StateCapability Capability) const noexcept;

	// 選択中ステートに対応する既定アニメーションクリップ名(未知は空文字).
	const char* FindClipName() const;

	// スクラブ時刻をアクターへ反映する(未再生ならクリップを起動してから固定する).
	void ApplyScrub(MmdlActor& Actor);

	// 選択したステートの編集項目と再生操作を表示(ImGui用).
	void DrawStateTracks(MmdlActor& Actor);

	// 通常回避を選択中か.
	bool IsDodge() const noexcept;

	// ステート編集に対応するアクションを選択中か.
	bool IsExtendedState() const noexcept;

	// プレビュー原点からの水平移動距離を算出.
	float PreviewDistance(float Seconds) const noexcept;

	// タイムラインバーの描画とドラッグ編集・スクラブ(ImGui用).
	void DrawTimeline(MmdlActor& Actor);

	// ドラッグ確定: 値が変わっていればUndo履歴へ積む(スクラブは履歴対象外).
	void CommitDrag();

	/**********************************************************
	* @brief        : インスペクターの値を増減またはトグルし、Undo履歴へ登録する.
	* @param[in,out]: Actor     プレビュー対象.
	* @param[in]    : Direction 増減方向(-1または+1).
	**********************************************************/
	void AdjustInspectorValue(MmdlActor& Actor, float Direction);

	/**********************************************************
	* @brief        : アニメーションクリップを前後に切り替える.
	* @param[in,out]: Actor     プレビュー対象.
	* @param[in]    : Direction 切替方向(-1または+1).
	**********************************************************/
	void CycleClip(MmdlActor& Actor, int Direction);

	// 現在のステートで有効なタイムライントラック一覧を並べる.
	std::size_t GetActiveTimelineTracks(std::array<TimelineTrackKind, 5>& OutTracks) const noexcept;

	// 現在の選択に応じたインスペクター項目を固定配列へ並べる(無効な項目は含めない).
	std::size_t GetInspectorFields(std::array<InspectorField, 16>& OutFields) const noexcept;
	bool IsToggleInspectorField(InspectorField Field) const noexcept;
	std::string FormatInspectorValue(InspectorField Field) const;
	const char* GetInspectorLabel(InspectorField Field) const noexcept;

	// 未保存時の切り替え・再読込・終了を確定する.
	void ApplyPendingAction(MmdlActor& Actor);

	// タイムライン全体の表示範囲(秒. 最長区間末尾に余白を足した値).
	float TimeMax() const;

private:
	static constexpr float        BAR_HEIGHT     = 48.0f; // タイムラインバーの高さ(pixel).
	static constexpr float        HANDLE_GRAB_PX = 7.0f;  // 右端ハンドル/マーカーを掴める幅(pixel).
	static constexpr const char*  JSON_DIR       = "Data\\Json\\Player\\AttackCombo"; // 攻撃設定の保存先.

	std::vector<std::string> m_FileNames;     // ImGuiコンボ用の表示名一覧.
	PlayerState::eID         m_SelectedState; // 現在選択中のステートID.
	std::string              m_SelectedFile;  // 現在選択中の識別キー.
	std::filesystem::path    m_SelectedPath;  // 現在選択中のJSONパス.
	SettingsData             m_Data;          // 編集中の値.
	SettingsData             m_SavedData;     // 最後に読み込んだ/保存した値.
	std::string              m_ClipName;      // 対応するアニメーションクリップ名.
	std::string              m_SavedClipName; // 最後に読み込んだ/保存したクリップ名.

	int          m_SelectedWindow;         // 強調表示中のColliderWindow(-1=なし).
	float        m_ScrubSeconds;           // スクラブ中の再生位置(秒).
	DragMode     m_DragMode;               // 現在のドラッグ状態.
	bool         m_DragMoved;              // ドラッグ開始後にポインタを動かしたか.
	float        m_DragStartCursorX;       // ドラッグ開始時のマウスX座標.
	int          m_DragWindow;             // ドラッグ中のColliderWindow(-1=なし).
	float        m_DragGrabOffset;         // 掴んだ位置から区間Startまでのオフセット(秒).
	SettingsData m_DragStartSnapshot;      // ドラッグ開始時の値(Undo用の旧状態スナップショット).
	bool         m_IsSaveFailed;           // 保存失敗.
	bool         m_IsLoadFailed;           // 読み込み失敗.
	bool         m_IsPreviewing;           // ステートの姿勢と本体移動を反映中.
	bool         m_IsClipReviewRequired;   // クリップ変更後の判定確認が必要.
	bool         m_IsPlayerModel;          // 本番用プレイヤーモデルを編集中.
	bool         m_IsPlaying;              // タイムラインを自動再生中.
	bool         m_IsStandaloneInitialized;// 専用画面用の初期読み込みが完了した.
	bool         m_IsSnapEnabled;          // 1/30秒刻みへ吸着する.
	float        m_TimelineZoom;           // タイムラインの拡大率.
	float        m_TimelineScrollSeconds;  // タイムラインの左端時刻.
	int          m_InspectorScrollRows;    // 右インスペクターの表示位置.
	InspectorField   m_InspectorField;     // 右のインスペクターで選択中の値.
	PendingAction    m_PendingAction;      // 未保存確認後の操作.
	PlayerState::eID m_PendingStateSelection; // 確認後に選択するステートID.
	EditorCommandStack m_Commands;         // Undo/Redo履歴(共通Editorフレームワーク).
#if _DEBUG
	bool m_IsClipAuthoring;                // クリップ制作画面を表示中か.
#endif
	PreviewGesture m_PreviewGesture;       // プレビュー内で始めたマウス操作.
	bool m_IsPreviewCameraAdjusted;        // 基準カメラから視点を変更したか.
	DirectX::XMFLOAT3 m_PreviewCameraTarget; // キャラクターの移動位置からの注視点オフセット.
	float m_PreviewCameraDistance;         // 注視点までの距離.
	float m_PreviewCameraYaw;              // 視点の水平角.
	float m_PreviewCameraPitch;            // 視点の垂直角.
};
