#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "EditorFramework/EditorCommandStack.h"
#include "BehaviorTree/BTEditorModel.h"
#include "BehaviorTree/RootNode.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026-08-23.
* @brief     : Behavior Treeの編集と保存を行う.
**********************************************************************************/

class BTTreeEditor final
{
public:
	// Actionの実行関数レジストリ(名前→処理. BuildRuntime()が参照する).
	using ActionRegistry = std::map<std::string, std::function<NodeStatus()>>;

public:
	BTTreeEditor();
	~BTTreeEditor() = default;

	BTTreeEditor(const BTTreeEditor&) = delete;
	BTTreeEditor& operator=(const BTTreeEditor&) = delete;
	BTTreeEditor(BTTreeEditor&&) = delete;
	BTTreeEditor& operator=(BTTreeEditor&&) = delete;

	// 毎フレーム呼ぶ. ツリー編集・保存/読込を行う.
	void Draw();

	// 現在のモデルからランタイムツリーを構築する(Actionsに無いAction名はFailure扱い).
	// DEBUGビルドでは実行中のAction名がGetLastActiveAction()で取得できるよう接続される.
	std::unique_ptr<RootNode> BuildRuntime(const ActionRegistry& Actions);

#if _DEBUG
	// デバッグ表示用: 直近にTickされたActionノード名(実体がDEBUGビルド限定のためgetterもガードを揃える).
	const std::string& GetLastActiveAction() const noexcept { return *m_spLastActiveAction; }
#endif

	// 編集データを一括差し替える(Undo/Redoコマンドから履歴復元に使う).
	void ApplyModel(const BTTreeModel& Model);

private:
	/**********************************************************
	* @brief     : ツリー階層を再帰描画する.
	* @param[in]    : Id    ノードID.
	* @param[in]    : Depth 階層の深さ.
	* @param[in,out]: Path  描画中の経路.
	**********************************************************/
	void DrawNodeTree(const std::string& Id, int Depth, std::vector<std::string_view>& Path);

	// 選択中ノードに対する操作UI(子追加・削除・複製・プロパティ編集).
	void DrawSelectedPanel();

	/**********************************************************
	* @brief     : 編集操作を履歴に記録する.
	* @param[in] : pLabel    操作の表示名.
	* @param[in] : Operation モデルの編集処理.
	**********************************************************/
	void Mutate(const char* pLabel, const std::function<void(BTTreeModel&)>& Operation);

private:
	static constexpr const char* kDefaultFile = "Data\\Json\\BT\\demo_tree.json";

	BTTreeModel        m_Model;         // 編集中のツリーモデル(JSON可逆).
	EditorCommandStack m_Commands;      // Undo/Redo履歴(共通Editorフレームワーク).
	std::string        m_SelectedId;    // 選択中ノードID(空=なし).
	std::string        m_SaveStatus;    // 保存/読込の結果表示.
	std::string        m_FilePath;      // 保存先.
	int                m_NewNodeType;   // 子追加用の種別選択.
#if _DEBUG
	std::shared_ptr<std::string> m_spLastActiveAction; // 直近に実行されたAction名.
#endif
};
