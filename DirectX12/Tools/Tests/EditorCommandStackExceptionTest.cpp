#include "99_Utility/Debug/Imgui/EditorFramework/EditorCommandStack.h"
#include "ImGui/imgui.h"
#include <cstdlib>
#include <memory>
#include <stdexcept>

namespace {
struct Control { bool fail_execute{}; bool fail_undo{}; int destroyed{}; };
class Command final : public IEditorCommand {
public:
    Command(int& value, Control& control) : value_{value}, control_{control} {}
    ~Command() override { ++control_.destroyed; }
    void Execute() override { if (control_.fail_execute) { throw std::runtime_error("execute"); } ++value_; }
    void Undo() override { if (control_.fail_undo) { throw std::runtime_error("undo"); } --value_; }
    const char* GetLabel() const override { return "test"; }
private:
    int& value_;
    Control& control_;
};
}
namespace ImGui {
    ImGuiIO& GetIO() { std::abort(); }
    bool IsKeyPressed(ImGuiKey, bool) { std::abort(); }
    ImGuiKey GetKeyIndex(ImGuiKey) { std::abort(); }
}
int main() {
    int value{}; Control a{}, b{}, failing{}; EditorCommandStack stack{};
    stack.Execute(std::make_unique<Command>(value, a));
    stack.Execute(std::make_unique<Command>(value, b));
    if (!stack.Undo() || value != 1) return 1;
    failing.fail_execute = true;
    try { stack.Execute(std::make_unique<Command>(value, failing)); return 2; } catch (const std::runtime_error&) {}
    if (value != 1 || stack.GetUndoDepth() != 1 || stack.GetRedoDepth() != 1 || failing.destroyed != 1) return 3;
    a.fail_undo = true;
    try { stack.Undo(); return 4; } catch (const std::runtime_error&) {}
    if (value != 1 || stack.GetUndoDepth() != 1 || stack.GetRedoDepth() != 1) return 5;
    a.fail_undo = false;
    if (!stack.Undo() || value != 0 || stack.GetUndoDepth() != 0 || stack.GetRedoDepth() != 2) return 6;
    a.fail_execute = true;
    try { stack.Redo(); return 7; } catch (const std::runtime_error&) {}
    if (value != 0 || stack.GetUndoDepth() != 0 || stack.GetRedoDepth() != 2) return 8;
    a.fail_execute = false;
    if (!stack.Redo() || !stack.Redo() || value != 2 || stack.GetUndoDepth() != 2 || stack.CanRedo()) return 9;
    return 0;
}
