#include "99_Utility/Debug/Imgui/EditorFramework/EditorCommandStack.h"
#include "ImGui/imgui.h"

#include <cstdlib>
#include <memory>
#include <stdexcept>

namespace {
	struct FailureControl final
	{
		bool FailExecute{}; // 実行時に例外を送出する.
		bool FailUndo{};    // 取り消し時に例外を送出する.
		int Destroyed{};    // 破棄されたコマンドの数.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : 実行と取り消しに例外を発生させるテスト用コマンド.
	**********************************************************************************/
	class TestCommand final : public IEditorCommand
	{
	public:
		/**********************************************************
		* @brief         : テスト用コマンドを初期化する.
		* @param[in,out] : Value   操作対象の値.
		* @param[in,out] : Control 例外条件と破棄回数.
		**********************************************************/
		TestCommand(int& Value, FailureControl& Control) noexcept : m_Value{ Value }, m_Control{ Control } {}
		~TestCommand() override { ++m_Control.Destroyed; }
		void Execute() override { if (m_Control.FailExecute) { throw std::runtime_error("execute"); } ++m_Value; }
		void Undo() override { if (m_Control.FailUndo) { throw std::runtime_error("undo"); } --m_Value; }
		const char* GetLabel() const override { return "test"; }
	private:
		int& m_Value; // 操作対象の値.
		FailureControl& m_Control; // 例外条件と破棄回数.
	};
}

// このテストではキーボード入力を使わない.
namespace ImGui {
	ImGuiIO& GetIO() { std::abort(); }
	bool IsKeyPressed(ImGuiKey, bool) { std::abort(); }
	ImGuiKey GetKeyIndex(ImGuiKey) { std::abort(); }
}

int main()
{
	int value{};
	FailureControl first{}, second{}, failing{};
	EditorCommandStack stack{};

	// 取り消し履歴を作り、失敗した実行が履歴を消さないことを確認する.
	stack.Execute(std::make_unique<TestCommand>(value, first));
	stack.Execute(std::make_unique<TestCommand>(value, second));
	if (!stack.Undo() || value != 1) return 1;
	failing.FailExecute = true;
	try { stack.Execute(std::make_unique<TestCommand>(value, failing)); return 2; } catch (const std::runtime_error&) {}
	if (value != 1 || stack.GetUndoDepth() != 1 || stack.GetRedoDepth() != 1 || failing.Destroyed != 1) return 3;

	// 取り消しに失敗した操作を再試行する.
	first.FailUndo = true;
	try { stack.Undo(); return 4; } catch (const std::runtime_error&) {}
	if (value != 1 || stack.GetUndoDepth() != 1 || stack.GetRedoDepth() != 1) return 5;
	first.FailUndo = false;
	if (!stack.Undo() || value != 0 || stack.GetUndoDepth() != 0 || stack.GetRedoDepth() != 2) return 6;

	// やり直しに失敗しても残りの操作を続けられることを確認する.
	first.FailExecute = true;
	try { stack.Redo(); return 7; } catch (const std::runtime_error&) {}
	if (value != 0 || stack.GetUndoDepth() != 0 || stack.GetRedoDepth() != 2) return 8;
	first.FailExecute = false;
	if (!stack.Redo() || !stack.Redo() || value != 2 || stack.GetUndoDepth() != 2 || stack.CanRedo()) return 9;
	return 0;
}
