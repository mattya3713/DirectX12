from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text(encoding='utf-8-sig')
def part(start, end):
    i = source.index(start)
    return source[i:source.index(end, i)]

equals = part('bool SettingsEquals(', '\n\t/**********************************************************************************')
command = part('class TimelineStateCommand final', '\n\t};') + '\n};\n'
ctor = part('ActionTimelineEditor::ActionTimelineEditor()', '// 編集画面を描画する.')
camera_defaults = '\n'.join(part(f'constexpr float {name}', '\n') for name in ('PREVIEW_DISTANCE', 'PREVIEW_PITCH'))
apply = part('void ActionTimelineEditor::ApplySettings(', '// アクションのファイル一覧を更新する.')
draw_start = part('void ActionTimelineEditor::Draw(', '// 数値直接入力') + 'ImGui::End();\n}\n'
start = source.index('void ActionTimelineEditor::CommitDrag(')
body = source.index('{', start)
depth = 0
for i in range(body, len(source)):
    if source[i] == '{': depth += 1
    elif source[i] == '}':
        depth -= 1
        if depth == 0:
            commit = source[start:i + 1]
            break
else:
    raise ValueError('CommitDrag body not closed')
prefix = r'''#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include <cstdlib>
#include <new>
#include "json/json.hpp"
#include "99_Utility/Debug/Imgui/EditorFramework/EditorCommandStack.h"
#define private public
#include "99_Utility/Debug/Imgui/ActionTimelineEditor.h"
#undef private
#include "ImGui/imgui.h"
static_assert(std::is_nothrow_move_assignable_v<ActionTimelineEditor::SettingsData>);
bool fail_allocation{};
void* operator new(std::size_t n) { if (fail_allocation) throw std::bad_alloc{}; if (auto p = std::malloc(n)) return p; throw std::bad_alloc{}; }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
#define IMGUI_JP(text) text
class MmdlActor {};
ImGuiIO::ImGuiIO() = default;
namespace ImGui {
ImGuiKey TestKey = ImGuiKey_None;
ImGuiIO& GetIO() { static ImGuiIO io{}; return io; }
void MemFree(void* p) { std::free(p); }
bool IsKeyPressed(ImGuiKey Key, bool) { return Key == TestKey; }
ImGuiKey GetKeyIndex(ImGuiKey Key) { return Key; }
void SetNextWindowPos(const ImVec2&, ImGuiCond, const ImVec2&) {}
bool Begin(const char*, bool*, ImGuiWindowFlags) { return true; }
void End() {}
}
bool ActionTimelineEditor::ScanFiles() { return true; }
bool ActionTimelineEditor::LoadSelected(MmdlActor*) { return false; }
namespace {
'''
test = r'''
int main() {
 ActionTimelineEditor e{};
 e.m_DragStartSnapshot = e.m_Data;
 e.m_DragMode = ActionTimelineEditor::DragMode::MoveComboStart;
 e.m_Data.ComboStartTime = 0.5f;
 try { fail_allocation = true; e.CommitDrag(); fail_allocation = false; return 1; }
 catch (const std::bad_alloc&) { fail_allocation = false; }
 if (e.m_Data.ComboStartTime != 0.0f || e.m_DragMode != ActionTimelineEditor::DragMode::None || e.m_Commands.CanUndo()) return 2;
 e.m_DragStartSnapshot = e.m_Data;
 e.m_DragMode = ActionTimelineEditor::DragMode::MoveComboStart;
 e.m_Data.ComboStartTime = 0.5f;
 e.CommitDrag();
 if (e.m_Data.ComboStartTime != 0.5f || e.m_DragMode != ActionTimelineEditor::DragMode::None || e.m_Commands.GetUndoDepth() != 1) return 3;
 if (!e.m_Commands.Undo() || e.m_Data.ComboStartTime != 0.0f) return 4;
 if (!e.m_Commands.Redo() || e.m_Data.ComboStartTime != 0.5f) return 5;
 e.m_DragStartSnapshot = e.m_Data;
 e.m_DragMode = ActionTimelineEditor::DragMode::MoveComboStart;
 e.CommitDrag();
 if (e.m_Commands.GetUndoDepth() != 1 || e.m_DragMode != ActionTimelineEditor::DragMode::None) return 6;
 e.m_DragMode = ActionTimelineEditor::DragMode::Scrub;
 e.CommitDrag();
 if (e.m_Commands.GetUndoDepth() != 1 || e.m_DragMode != ActionTimelineEditor::DragMode::None) return 7;

 // An uncommitted timeline drag must not consume either shortcut.
 MmdlActor actor{};
 ImGui::GetIO().KeyCtrl = true;
 ImGui::TestKey = ImGuiKey_Z;
 e.m_DragStartSnapshot = e.m_Data;
 e.m_DragMode = ActionTimelineEditor::DragMode::MoveComboStart;
 e.m_Data.ComboStartTime = 0.75f;
 e.Draw(actor);
 if (e.m_Data.ComboStartTime != 0.75f || e.m_Commands.GetUndoDepth() != 1) return 8;
 e.CommitDrag();
 if (e.m_Commands.GetUndoDepth() != 2) return 9;
 e.Draw(actor);
 if (e.m_Data.ComboStartTime != 0.5f || e.m_Commands.GetUndoDepth() != 1) return 10;

 ImGui::TestKey = ImGuiKey_Y;
 e.m_DragStartSnapshot = e.m_Data;
 e.m_DragMode = ActionTimelineEditor::DragMode::MoveComboStart;
 e.m_Data.ComboStartTime = 0.6f;
 e.Draw(actor);
 if (e.m_Data.ComboStartTime != 0.6f || e.m_Commands.GetUndoDepth() != 1) return 11;

 // Scrubbing has no edit snapshot to protect.
 e.m_Data = e.m_DragStartSnapshot;
 e.m_DragMode = ActionTimelineEditor::DragMode::Scrub;
 e.Draw(actor);
 if (e.m_Data.ComboStartTime != 0.75f || e.m_Commands.GetUndoDepth() != 2) return 12;
 return 0;
}
'''
Path(sys.argv[2]).write_text(prefix + equals + command + camera_defaults + '\n}\n' + ctor + draw_start + apply + commit + test, encoding='utf-8-sig')
