#pragma once

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

#include "EditorFramework/EditorCommandStack.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/ActionTimelineSettings.h"

class MmdlActor;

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
			, OverrideMotion	{ false }
			, OverrideBlend		{ false }
			, SwordRadiusScale	{ 1.0f }
			, SwordShift		{ 0.0f }
		{
		}

		float ComboStartTime;    // 次段の入力受付開始(秒).
		float MinComboTransTime; // 次段へ遷移できる最短時刻(秒).
		float ComboEndTime;      // 入力受付とアクションの終了時刻(秒).

		std::vector<WindowParam> Windows; // 攻撃判定の区間.
		ActionTimelineSettings::Tracks Tracks; // 再生・移動・判定の編集値.

		bool  OverrideMotion;   // 個別の踏み込み設定を保存する.
		bool  OverrideBlend;    // 自動ブレンドを上書きする.
		float SwordRadiusScale; // 剣判定の半径倍率.
		float SwordShift;       // 剣の中心線方向へのオフセット.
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

	// 本体移動と当たり判定を重ねて描画.
	void DrawPreviewOverlay(const MmdlActor& Actor) const;

	// 編集データを一括差し替える(Undo/Redoコマンドから履歴復元に使う).
	void ApplySettings(const SettingsData& Data);

	// 編集中データの取得.
	const SettingsData& GetSettings() const noexcept { return m_Data; }

	// 数値直接入力等でドラッグ編集と異なる範囲外の値になった場合、同じ制約へ
	// クランプする(戻り値=補正が発生したか. UIへ警告表示するために使う).
	// 静的メンバ関数(単体テストからも直接呼び出し可能).
	static bool ClampSettings(SettingsData& Data)
	{
		bool was_clamped = false;

		const auto clamp_check = [&was_clamped](float Value, float Min, float Max) {
			// NaNは範囲を比較できないため、下限へ置換する.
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

		// 判定区間: 開始>=0、長さ>0、開始+長さ<=終了時刻.
		for (WindowParam& window : Data.Windows)
		{
			window.Start    = clamp_check(window.Start, 0.0f, std::max(0.0f, Data.ComboEndTime - 0.01f));
			window.Duration = clamp_check(window.Duration, 0.01f,
				std::max(0.01f, Data.ComboEndTime - window.Start));
		}

		// コンボ時間: 受付開始 <= 最低遷移 <= 終了(順序制約のためこの順でクランプする).
		Data.ComboStartTime    = clamp_check(Data.ComboStartTime, 0.0f, Data.ComboEndTime);
		Data.MinComboTransTime = clamp_check(Data.MinComboTransTime, Data.ComboStartTime, Data.ComboEndTime);

		return was_clamped;
	}

private:
	// タイムライン上のドラッグ操作の種別.
	enum class DragMode
	{
		None,
		Scrub,        // バー空き部分のドラッグ(再生位置のスクラブ).
		MoveWindow,   // 区間本体のドラッグ(Start移動).
		ResizeWindow, // 区間右端ハンドルのドラッグ(Duration変更).
		MoveComboStart,
		MoveMinTrans,
	};

private:
	// AttackComboフォルダの*.jsonを走査して選択肢を作る.
	bool ScanFiles();

	// 選択中のJSONを読み込む(pActorが非nullなら対応クリップを先頭から再生し直す).
	bool LoadSelected(MmdlActor* pActor);

	// 選択中のJSONへ編集結果を書き戻す.
	bool SaveSelected();

	// 選択中ファイル名に対応するアニメーションクリップ名(未知は空文字).
	const char* FindClipName() const;

	// スクラブ時刻をアクターへ反映する(未再生ならクリップを起動してから固定する).
	void ApplyScrub(MmdlActor& Actor);

	// 選択したステートの編集項目と再生操作を表示.
	void DrawStateTracks(MmdlActor& Actor);

	// 通常回避を選択中か.
	bool IsDodge() const noexcept;

	// ステート編集に対応するアクションを選択中か.
	bool IsExtendedState() const noexcept;

	// プレビュー原点からの水平移動距離を算出.
	float PreviewDistance(float Seconds) const noexcept;

	// タイムラインバーの描画とドラッグ編集・スクラブ.
	void DrawTimeline(MmdlActor& Actor);

	// ドラッグ確定: 値が変わっていればUndo履歴へ積む(スクラブは履歴対象外).
	void CommitDrag();

	// タイムライン全体の表示範囲(秒. 最長区間末尾に余白を足した値).
	float TimeMax() const;

private:
	static constexpr float        BAR_HEIGHT    = 48.0f; // タイムラインバーの高さ(pixel).
	static constexpr float        HANDLE_GRAB_PX = 7.0f;  // 右端ハンドル/マーカーを掴める幅(pixel).
	static constexpr const char*  JSON_DIR      = "Data\\Json\\Player\\AttackCombo"; // 編集対象の保存先.

	std::vector<std::string> m_FileNames;    // 選択肢(JSONファイル名).
	std::string              m_SelectedFile; // 現在選択中のJSONファイル名.
	std::filesystem::path    m_SelectedPath; // 現在選択中のJSONフルパス.
	SettingsData             m_Data;         // 編集中の値.
	std::string              m_ClipName;     // 対応するアニメーションクリップ名.

	int      m_SelectedWindow; // 強調表示中のColliderWindow(-1=なし).
	float    m_ScrubSeconds;   // スクラブ中の再生位置(秒).
	DragMode m_DragMode;       // 現在のドラッグ状態.
	int      m_DragWindow;     // ドラッグ中のColliderWindow(-1=なし).
	float    m_DragGrabOffset; // 掴んだ位置から区間Startまでのオフセット(秒).
	SettingsData m_DragStartSnapshot;            // ドラッグ開始時の値(Undo用の旧状態スナップショット).
	bool m_IsSaveFailed;  // 保存失敗.
	bool m_IsLoadFailed;  // 読み込み失敗.
	bool m_IsPreviewing;  // ステートの姿勢と本体移動を反映中.
	bool m_IsClipReviewRequired; // クリップ変更後の判定確認が必要.
	bool m_IsPlayerModel;        // 本番用プレイヤーモデルを編集中.
	bool m_IsPlaying;           // タイムラインを自動再生中.
	EditorCommandStack m_Commands;               // Undo/Redo履歴(共通Editorフレームワーク).
};
