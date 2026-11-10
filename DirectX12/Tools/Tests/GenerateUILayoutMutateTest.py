from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text(encoding='utf-8-sig')
def part(start, end):
    i = source.index(start)
    return source[i:source.index(end, i)]

command = part('class UIModelCommand final', '\n\t};') + '\n};\n'
ctor = part('UILayoutEditor::UILayoutEditor()', '// 編集データを一括差し替える.')
apply = part('void UILayoutEditor::ApplyModel(', '// 編集操作は' if '// 編集操作は' in source else '// 編集操作をスナップショット')
start = source.index('void UILayoutEditor::Mutate(')
end = source.index('// ドラッグ開始時のスナップショットを記録する.', start)
mutate = source[start:end]
prefix = r'''#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <stdexcept>
#include <cstdlib>
#include <new>
#include "99_Utility/Debug/Imgui/EditorFramework/EditorCommandStack.h"
#include "00_Game/10_Object/30_UIObject/UILayoutModel.h"
#define private public
#include "99_Utility/Debug/Imgui/UILayoutEditor.h"
#undef private
#include "ImGui/imgui.h"
bool fail_allocation{};
void* operator new(std::size_t n) { if (fail_allocation) throw std::bad_alloc{}; if (auto p = std::malloc(n)) return p; throw std::bad_alloc{}; }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
namespace ImGui {
ImGuiIO& GetIO() { std::abort(); }
bool IsKeyPressed(ImGuiKey, bool) { std::abort(); }
ImGuiKey GetKeyIndex(ImGuiKey) { std::abort(); }
}
namespace {
'''
test = r'''
int main() {
 UILayoutEditor e{};
 UIElementDesc item{}; item.Id = "id"; e.m_Model.Elements.push_back(item); e.m_SelectedId = "id";
 try { e.Mutate("throw", [](UILayoutModel& m) { m.Elements[0].Name = "x"; throw std::runtime_error("test"); }); return 1; }
 catch (const std::runtime_error&) {}
 if (!e.m_Model.Elements[0].Name.empty() || e.m_Commands.CanUndo() || e.m_SelectedId != "id") return 2;
 try { e.Mutate("allocate", [](UILayoutModel& m) { m.Elements[0].Name = "x"; fail_allocation = true; }); return 3; }
 catch (const std::bad_alloc&) { fail_allocation = false; }
 if (!e.m_Model.Elements[0].Name.empty() || e.m_Commands.CanUndo()) return 4;
 e.Mutate("success", [](UILayoutModel& m) { m.Elements[0].Name = "x"; });
 if (e.m_Model.Elements[0].Name != "x" || e.m_Commands.GetUndoDepth() != 1 || e.m_SelectedId != "id") return 5;
 e.Mutate("noop", [](UILayoutModel&) {});
 if (e.m_Commands.GetUndoDepth() != 1) return 6;
 if (!e.m_Commands.Undo() || !e.m_Model.Elements[0].Name.empty()) return 7;
 if (!e.m_Commands.Redo() || e.m_Model.Elements[0].Name != "x") return 8;
 return 0;
}
'''
Path(sys.argv[2]).write_text(prefix + command + '\n}\n' + ctor + apply + mutate + test, encoding='utf-8-sig')
