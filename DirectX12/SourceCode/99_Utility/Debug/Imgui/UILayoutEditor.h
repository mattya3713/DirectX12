#pragma once

#include <functional>
#include <string>

#include "EditorFramework/EditorCommandStack.h"
#include "00_Game/10_Object/30_UIObject/UILayoutModel.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : UIレイアウトを編集・保存する.
**********************************************************************************/

class UILayoutEditor final
{
public:
	UILayoutEditor();
	~UILayoutEditor() = default;

	// 履歴が保持する編集対象のアドレスを固定する.
	UILayoutEditor(const UILayoutEditor&) = delete;
	UILayoutEditor& operator=(const UILayoutEditor&) = delete;
	UILayoutEditor(UILayoutEditor&&) = delete;
	UILayoutEditor& operator=(UILayoutEditor&&) = delete;

	// 毎フレーム呼ぶ. レイアウト編集・プレビュー・保存/読込を行う.
	void Draw();

	// 編集データを一括差し替える(Undo/Redoコマンドから履歴復元に使う).
	void ApplyModel(const UILayoutModel& Model);

private:
	// 要素一覧(レイヤー順)の描画.
	void DrawElementList();

	// 選択中要素に対する操作UI(プロパティ編集・複製・削除).
	void DrawSelectedPanel();

	// アンカー配置のプレビュー描画(ドラッグ移動もここで処理する).
	void DrawPreview();

	/**********************************************************
	* @brief     : 編集操作を履歴に記録する.
	* @param[in] : pLabel    履歴が残る間有効な操作名(非所有).
	* @param[in] : Operation モデルを編集する処理.
	**********************************************************/
	void Mutate(const char* pLabel, const std::function<void(UILayoutModel&)>& Operation);

	// ドラッグ開始時のスナップショットを記録する.
	void BeginDrag();

	// ドラッグ終了時に変化があれば履歴へ積む. 操作名は履歴が残る間有効であること.
	void EndDrag(const char* pLabel);

	/**********************************************************
	* @brief     : 選択解像度を取得する.
	* @param[out]: OutWidth  幅(px).
	* @param[out]: OutHeight 高さ(px).
	**********************************************************/
	void GetResolution(float& OutWidth, float& OutHeight) const noexcept;

	// 保存先のレイアウトを読み込む.
	void LoadLayout();

private:
	static constexpr const char* DEFAULT_FILE = "Data\\Json\\UI\\layout.json";
	static constexpr float PREVIEW_WIDTH  = 480.0f; // プレビュー描画幅(px).
	static constexpr float PREVIEW_HEIGHT = 270.0f; // プレビュー描画高さ(px).

	UILayoutModel       m_Model;      // 編集中のレイアウトモデル(JSON可逆).
	EditorCommandStack  m_Commands;   // Undo/Redo履歴(共通Editorフレームワーク).
	std::string         m_SelectedId; // 選択中要素ID(空=なし).
	std::string         m_SaveStatus; // 保存/読込の結果表示.
	std::string         m_FilePath;             // 保存先のパス.
	int                 m_NewElementType;       // 追加用の種別選択.
	int                 m_ResolutionIndex;      // プレビュー解像度プリセット.
	bool                m_IsDragging;           // プレビュードラッグ中.
	float               m_GrabOffsetX;          // 掴んだ位置と要素原点のずれX.
	float               m_GrabOffsetY;          // 掴んだ位置と要素原点のずれY.
	UILayoutModel       m_DragOldModel;         // ドラッグ開始時のモデル(履歴用).
};
