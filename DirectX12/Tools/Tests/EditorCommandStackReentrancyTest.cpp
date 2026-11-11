#include "99_Utility/Debug/Imgui/EditorFramework/EditorCommandStack.h"
#include "ImGui/imgui.h"

#include <cstdlib>
#include <functional>
#include <memory>
#include <stdexcept>
#include <type_traits>

static_assert(!std::is_copy_constructible_v<EditorCommandStack>);
static_assert(!std::is_copy_assignable_v<EditorCommandStack>);
static_assert(!std::is_move_constructible_v<EditorCommandStack>);
static_assert(!std::is_move_assignable_v<EditorCommandStack>);

namespace {
	constexpr int EXECUTE_PHASE = 0;
	constexpr int UNDO_PHASE = 1;
	constexpr int REDO_PHASE = 2;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : 操作中に別の履歴操作を呼び出すテスト用コマンド.
	**********************************************************************************/
	class TestCommand final : public IEditorCommand
	{
	public:
		/**********************************************************
		* @brief         : テスト用コマンドを初期化する.
		* @param[in,out] : Value    操作対象の値.
		* @param[in]     : Callback 操作中に実行する処理.
		**********************************************************/
		TestCommand(int& Value, std::function<void()>& Callback) noexcept : m_Value{ Value }, m_Callback{ Callback } {}
		void Execute() override { if (m_Callback) { m_Callback(); } ++m_Value; }
		void Undo() override { if (m_Callback) { m_Callback(); } --m_Value; }
		const char* GetLabel() const override { return "test"; }
	private:
		int& m_Value; // 操作対象の値. // 操作対象の値.
		std::function<void()>& m_Callback; // 操作中に実行する処理. // 操作中に実行する処理.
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
	for (int phase{ EXECUTE_PHASE }; phase <= REDO_PHASE; ++phase) {
		for (int action{}; action != 4; ++action) {
			int value{}, other_value{};
			std::function<void()> callback{}, other_callback{};
			EditorCommandStack stack{}, other{};
			if (phase != EXECUTE_PHASE) {
				stack.Execute(std::make_unique<TestCommand>(value, callback));
				if (phase == REDO_PHASE && !stack.Undo()) return 1;
			}
			// 操作中の同じ履歴に対する再入を拒否する.
			callback = [&] {
				switch (action) {
				case 0: stack.Execute(nullptr); break;
				case 1: stack.Undo(); break;
				case 2: stack.Redo(); break;
				case 3: stack.Clear(); break;
				}
			};
			try {
				if (phase == EXECUTE_PHASE) stack.Execute(std::make_unique<TestCommand>(value, callback));
				else if (phase == UNDO_PHASE) stack.Undo();
				else stack.Redo();
				return 2;
			} catch (const std::logic_error&) {}
			if (value != (phase == UNDO_PHASE ? 1 : 0)) return 3;
			if (stack.GetUndoDepth() != (phase == UNDO_PHASE ? 1u : 0u)) return 4;
			if (stack.GetRedoDepth() != (phase == REDO_PHASE ? 1u : 0u)) return 5;
			// 別の履歴への操作は通ることを確認する.
			callback = [&] { other.Execute(std::make_unique<TestCommand>(other_value, other_callback)); };
			if (phase == EXECUTE_PHASE) stack.Execute(std::make_unique<TestCommand>(value, callback));
			else if (phase == UNDO_PHASE) { if (!stack.Undo()) return 6; }
			else if (!stack.Redo()) return 7;
			if (other_value != 1) return 8;
			stack.Clear();
		}
	}
	return 0;
}
