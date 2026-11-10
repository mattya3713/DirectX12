#include "EditorCommandStack.h"

#include "../ImGuiManager.h" // imgui.hはImGuiManager.h経由でincludeされる(サブディレクトリのため相対パス).
#include <stdexcept>

namespace
{
	// 操作前に履歴の追加先を確保する.
	void EnsureCapacity(std::vector<std::unique_ptr<IEditorCommand>>& Stack)
	{
		if (Stack.size() < Stack.capacity()) { return; }
		const std::size_t capacity{ Stack.capacity() };
		const std::size_t maximum{ Stack.max_size() };
		if (capacity == maximum) { throw std::length_error("editor command history is full"); }
		const std::size_t next{ capacity == 0 ? 1 : (capacity > maximum / 2 ? maximum : capacity * 2) };
		Stack.reserve(next);
	}

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : 履歴の操作中フラグを管理する.
	* @pattern   : RAII.
	**********************************************************************************/
	class OperationGuard final
	{
	public:
		// 同じ履歴への再入を拒否する.
		explicit OperationGuard(bool& InOperation)
			: m_InOperation { InOperation }
		{
			if (m_InOperation) { throw std::logic_error("EditorCommandStack operation reentry is not supported"); }
			m_InOperation = true;
		}

		~OperationGuard() noexcept { m_InOperation = false; }

		OperationGuard(const OperationGuard&) = delete;
		OperationGuard& operator=(const OperationGuard&) = delete;

	private:
		bool&	m_InOperation;
	};
}

// コマンドをExecuteしてUndoスタックへ積む.
void EditorCommandStack::Execute(std::unique_ptr<IEditorCommand> Command)
{
	OperationGuard guard{ m_InOperation };

	if (!Command) { return; }

	EnsureCapacity(m_UndoStack);
	Command->Execute();
	m_RedoStack.clear();
	m_UndoStack.push_back(std::move(Command));
}

// 直前の操作を取り消す.
bool EditorCommandStack::Undo()
{
	OperationGuard guard{ m_InOperation };

	if (m_UndoStack.empty()) { return false; }

	EnsureCapacity(m_RedoStack);
	IEditorCommand& command = *m_UndoStack.back();
	command.Undo();
	m_RedoStack.push_back(std::move(m_UndoStack.back()));
	m_UndoStack.pop_back();
	return true;
}

// 取り消した操作をやり直す.
bool EditorCommandStack::Redo()
{
	OperationGuard guard{ m_InOperation };

	if (m_RedoStack.empty()) { return false; }

	EnsureCapacity(m_UndoStack);
	IEditorCommand& command = *m_RedoStack.back();
	command.Execute();
	m_UndoStack.push_back(std::move(m_RedoStack.back()));
	m_RedoStack.pop_back();
	return true;
}

// Ctrl+Z(取り消し)/Ctrl+YまたはCtrl+Shift+Z(やり直し)を検出して処理する.
void EditorCommandStack::HandleShortcuts()
{
	ImGuiIO& io = ImGui::GetIO();
	if (!io.KeyCtrl) { return; }

	// Ctrl+Shift+ZはRedoの別操作(一般的なエディタと同じ).
	if (ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Z)))
	{
		if (io.KeyShift)
		{
			Redo();
		}
		else
		{
			Undo();
		}
	}
	else if (ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Y)))
	{
		Redo();
	}
}

// スタックを空にする.
void EditorCommandStack::Clear()
{
	OperationGuard guard{ m_InOperation };

	m_UndoStack.clear();
	m_RedoStack.clear();
}
