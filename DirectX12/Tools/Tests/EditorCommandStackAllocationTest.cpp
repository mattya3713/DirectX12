#include "99_Utility/Debug/Imgui/EditorFramework/EditorCommandStack.h"

#include "ImGui/imgui.h"

#include <cstdlib>
#include <memory>
#include <new>
#include <utility>

namespace {
	bool g_FailAllocation{ false };

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : 履歴の確保失敗時に実行対象が変わらないことを確認するコマンド.
	**********************************************************************************/
	class TestCommand final : public IEditorCommand
	{
	public:
		explicit TestCommand(int& Value) noexcept : m_Value{ Value } {}
		void Execute() override { ++m_Value; }
		void Undo() override { --m_Value; }
		const char* GetLabel() const override { return "test"; }
	private:
		int& m_Value;
	};
}

void* operator new(std::size_t Size)
{
	if (g_FailAllocation) { throw std::bad_alloc{}; }
	if (void* p_memory{ std::malloc(Size) }) { return p_memory; }
	throw std::bad_alloc{};
}

void operator delete(void* pMemory) noexcept { std::free(pMemory); }
void operator delete(void* pMemory, std::size_t) noexcept { std::free(pMemory); }

// このテストではキーボード入力を使わない.
namespace ImGui {
	ImGuiIO& GetIO() { std::abort(); }
	bool IsKeyPressed(ImGuiKey, bool) { std::abort(); }
	ImGuiKey GetKeyIndex(ImGuiKey) { std::abort(); }
}

// 履歴確保に失敗しても操作と履歴が変わらないことを確認する.
int main()
{
	int value{};
	EditorCommandStack stack{};
	auto command{ std::make_unique<TestCommand>(value) };
	g_FailAllocation = true;
	try { stack.Execute(std::move(command)); return 1; }
	catch (const std::bad_alloc&) {}
	g_FailAllocation = false;
	if (value != 0 || stack.CanUndo() || stack.CanRedo()) { return 2; }

	stack.Execute(std::make_unique<TestCommand>(value));
	if (value != 1 || stack.GetUndoDepth() != 1) { return 3; }
	g_FailAllocation = true;
	try { stack.Undo(); return 4; }
	catch (const std::bad_alloc&) {}
	g_FailAllocation = false;
	if (value != 1 || stack.GetUndoDepth() != 1 || stack.CanRedo()) { return 5; }
	if (!stack.Undo() || value != 0 || !stack.CanRedo()) { return 6; }
	if (!stack.Redo() || value != 1 || !stack.CanUndo()) { return 7; }
	return 0;
}
