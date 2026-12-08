from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text(encoding='utf-8-sig')
def part(start, end):
    i = source.index(start)
    return source[i:source.index(end, i)]

ctor = part('ActionTimelineEditor::ActionTimelineEditor()', '// 編集画面を描画する.')
camera_defaults = '\n'.join(part(f'constexpr float {name}', '\n') for name in ('PREVIEW_DISTANCE', 'PREVIEW_PITCH'))
apply = part('void ActionTimelineEditor::ApplySettings(', '// アクションのファイル一覧を更新する.')
prefix = r'''#include <cstdlib>
#include <new>
#include <type_traits>
#include <utility>
#include "99_Utility/Debug/Imgui/ActionTimelineEditor.h"
static_assert(std::is_nothrow_move_assignable_v<ActionTimelineEditor::SettingsData>);
bool fail_allocation{};
void* operator new(std::size_t n) { if (fail_allocation) throw std::bad_alloc{}; if (auto p = std::malloc(n)) return p; throw std::bad_alloc{}; }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
bool ActionTimelineEditor::ScanFiles() { return true; }
bool ActionTimelineEditor::LoadSelected(MmdlActor*) { return false; }
'''
test = r'''
int main() {
 ActionTimelineEditor editor{};
 auto replacement{ editor.GetSettings() };
 replacement.ComboStartTime = 0.5f;
 replacement.Windows.push_back({ 0.2f, 0.3f });
 try { fail_allocation = true; editor.ApplySettings(replacement); fail_allocation = false; return 1; }
 catch (const std::bad_alloc&) { fail_allocation = false; }
 if (editor.GetSettings().ComboStartTime != 0.0f || !editor.GetSettings().Windows.empty()) return 2;
 editor.ApplySettings(replacement);
 if (editor.GetSettings().ComboStartTime != 0.5f || editor.GetSettings().Windows.size() != 1) return 3;
 fail_allocation = true;
 editor.ApplySettings(editor.GetSettings());
 fail_allocation = false;
 if (editor.GetSettings().ComboStartTime != 0.5f || editor.GetSettings().Windows.size() != 1) return 4;
 return 0;
}
'''
Path(sys.argv[2]).write_text(prefix + camera_defaults + '\n' + ctor + apply + test, encoding='utf-8-sig')
