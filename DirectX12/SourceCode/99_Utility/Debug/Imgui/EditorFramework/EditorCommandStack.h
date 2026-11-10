#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "IEditorCommand.h"
/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : エディタの操作履歴を管理する.
* @pattern   : Command.
**********************************************************************************/

class EditorCommandStack final
{
public:
	EditorCommandStack()
		: m_UndoStack {}
		, m_RedoStack {}
		, m_InOperation { false }
	{
	}

	// 所有者を固定する(コピー・移動でガード参照と履歴が壊れるため).
	EditorCommandStack(const EditorCommandStack&) = delete;
	EditorCommandStack& operator=(const EditorCommandStack&) = delete;
	EditorCommandStack(EditorCommandStack&&) = delete;
	EditorCommandStack& operator=(EditorCommandStack&&) = delete;

	// 同一スタックへの操作中の再入はlogic_errorで拒否する.
	// 操作が例外を送出した場合、履歴は維持する. 編集対象の復元はコマンド側で行う.
	// コマンドをExecuteしてUndoスタックへ積む(Redoスタックはクリアされる).
	void Execute(std::unique_ptr<IEditorCommand> Command);

	// 直前の操作を取り消す(スタックが空ならfalse).
	bool Undo();

	// 取り消した操作をやり直す(スタックが空ならfalse).
	bool Redo();

	// Ctrl+Z(取り消し)/Ctrl+YまたはCtrl+Shift+Z(やり直し)を検出して処理する.
	// ImGuiのフレーム内で毎フレーム呼ぶこと.
	void HandleShortcuts();

	// スタックを空にする(ファイル切替・再読込等、履歴が無意味になるタイミングで呼ぶ).
	void Clear();

	bool CanUndo() const noexcept { return !m_UndoStack.empty(); }
	bool CanRedo() const noexcept { return !m_RedoStack.empty(); }

	// デバッグ表示用: 現在のスタック深さ.
	std::size_t GetUndoDepth() const noexcept { return m_UndoStack.size(); }
	std::size_t GetRedoDepth() const noexcept { return m_RedoStack.size(); }

private:
	std::vector<std::unique_ptr<IEditorCommand>>	m_UndoStack; // 過去に実行したコマンド(末尾=最新).
	std::vector<std::unique_ptr<IEditorCommand>>	m_RedoStack; // Undo済みコマンド(末尾=直近に取消したもの).
	bool m_InOperation; // 操作中の再入防止.
};
