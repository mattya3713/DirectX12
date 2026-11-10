from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text(encoding='utf-8-sig')
def part(start, end):
    i = source.index(start)
    return source[i:source.index(end, i)]

command = part('class BTModelCommand final', '\n\t};') + '\n};\n'
ctor = part('BTTreeEditor::BTTreeEditor()', '// 編集画面を描画する.')
apply = part('void BTTreeEditor::ApplyModel(', '// ツリー階層を描画する.')
mutate_start = source.index('void BTTreeEditor::Mutate(')
body_start = source.index('{', mutate_start)
depth = 0
for index in range(body_start, len(source)):
    if source[index] == '{':
        depth += 1
    elif source[index] == '}':
        depth -= 1
        if depth == 0:
            mutate = source[mutate_start:index + 1]
            break
else:
    raise ValueError('Mutate body not closed')
prefix = r'''#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <stdexcept>
#include <type_traits>
#include <cstdlib>
#include <new>
#include "99_Utility/Debug/Imgui/EditorFramework/EditorCommandStack.h"
#include "BehaviorTree/BTEditorModel.h"
static_assert(std::is_nothrow_move_assignable_v<BTTreeModel>);
#include "BehaviorTree/RootNode.h"
#define private public
#include "99_Utility/Debug/Imgui/BTTreeEditor.h"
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
 BTTreeEditor e{};
 try { e.Mutate("throw", [](BTTreeModel& m) { m.RootId = "x"; throw std::runtime_error("test"); }); return 1; }
 catch (const std::runtime_error&) {}
 if (!e.m_Model.RootId.empty() || e.m_Commands.CanUndo()) return 2;
 try { e.Mutate("allocate", [](BTTreeModel& m) { m.RootId = "x"; fail_allocation = true; }); return 3; }
 catch (const std::bad_alloc&) { fail_allocation = false; }
 if (!e.m_Model.RootId.empty() || e.m_Commands.CanUndo()) return 4;
 e.Mutate("success", [](BTTreeModel& m) { m.RootId = "x"; });
 if (e.m_Model.RootId != "x" || e.m_Commands.GetUndoDepth() != 1) return 5;
 e.Mutate("noop", [](BTTreeModel&) {});
 if (e.m_Commands.GetUndoDepth() != 1) return 6;
 if (!e.m_Commands.Undo() || !e.m_Model.RootId.empty()) return 7;
 if (!e.m_Commands.Redo() || e.m_Model.RootId != "x") return 8;
 BTTreeEditor e2{};
 BTNodeDesc first{}; first.Id = "a"; first.Name = "before";
 BTNodeDesc second{}; second.Id = "b";
 e2.m_Model.Nodes = { first, second }; e2.m_Model.RootId = "a"; e2.m_SelectedId = "a";
 BTTreeModel replacement{ e2.m_Model };
 replacement.Nodes[0].Name = "after";
 replacement.Nodes[1].Name = std::string(200, 'x');
 try { fail_allocation = true; e2.ApplyModel(replacement); fail_allocation = false; return 9; }
 catch (const std::bad_alloc&) { fail_allocation = false; }
 if (e2.m_Model.Nodes[0].Name != "before" || !e2.m_Model.Nodes[1].Name.empty() || e2.m_SelectedId != "a") return 10;
 e2.ApplyModel(replacement);
 if (e2.m_Model.Nodes[0].Name != "after" || e2.m_Model.Nodes[1].Name.size() != 200 || e2.m_SelectedId != "a") return 11;
 fail_allocation = true;
 e2.ApplyModel(e2.m_Model);
 fail_allocation = false;
 if (e2.m_Model.Nodes[0].Name != "after" || e2.m_SelectedId != "a") return 12;
 return 0;
}
'''
Path(sys.argv[2]).write_text(prefix + command + '\n}\n' + ctor + apply + mutate + test, encoding='utf-8-sig')
