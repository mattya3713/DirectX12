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
class Command final : public IEditorCommand {
public:
    Command(int& value, std::function<void()>& callback) : value_{value}, callback_{callback} {}
    void Execute() override { if (callback_) callback_(); ++value_; }
    void Undo() override { if (callback_) callback_(); --value_; }
    const char* GetLabel() const override { return "test"; }
private:
    int& value_;
    std::function<void()>& callback_;
};
}
namespace ImGui {
ImGuiIO& GetIO() { std::abort(); }
bool IsKeyPressed(ImGuiKey, bool) { std::abort(); }
ImGuiKey GetKeyIndex(ImGuiKey) { std::abort(); }
}
int main() {
    for (int phase = 0; phase != 3; ++phase) {
        for (int action = 0; action != 4; ++action) {
            EditorCommandStack stack{}, other{};
            int value{}, other_value{};
            std::function<void()> callback{}, other_callback{};
            if (phase != 0) {
                stack.Execute(std::make_unique<Command>(value, callback));
                if (phase == 2 && !stack.Undo()) return 1;
            }
            callback = [&] {
                switch (action) {
                case 0: stack.Execute(nullptr); break;
                case 1: stack.Undo(); break;
                case 2: stack.Redo(); break;
                case 3: stack.Clear(); break;
                }
            };
            try {
                if (phase == 0) stack.Execute(std::make_unique<Command>(value, callback));
                else if (phase == 1) stack.Undo();
                else stack.Redo();
                return 2;
            } catch (const std::logic_error&) {}
            if (value != (phase == 1 ? 1 : 0)) return 3;
            if (stack.GetUndoDepth() != (phase == 1 ? 1u : 0u)) return 4;
            if (stack.GetRedoDepth() != (phase == 2 ? 1u : 0u)) return 5;
            callback = [&] { other.Execute(std::make_unique<Command>(other_value, other_callback)); };
            if (phase == 0) stack.Execute(std::make_unique<Command>(value, callback));
            else if (phase == 1) { if (!stack.Undo()) return 6; }
            else if (!stack.Redo()) return 7;
            if (other_value != 1) return 8;
            stack.Clear();
        }
    }
    return 0;
}
