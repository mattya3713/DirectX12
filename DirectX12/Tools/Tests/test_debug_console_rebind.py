from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
src = root / 'DirectX12/SourceCode'
code = (src / '99_Utility/Debug/Imgui/DebugConsole.cpp').read_text(encoding='utf-8-sig')

def function(signature):
    start = code.index(signature)
    opening = code.index('{', start)
    depth = 0
    for i in range(opening, len(code)):
        depth += (code[i] == '{') - (code[i] == '}')
        if depth == 0:
            return code[start:i + 1]
    raise ValueError('function body is incomplete')

program = r'''
#include <algorithm>
#include <cctype>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <type_traits>
#include <vector>
#define private public
#include "99_Utility/Debug/Imgui/DebugConsole.h"
#undef private
static_assert(!std::is_copy_constructible_v<DebugConsole>);
static_assert(!std::is_copy_assignable_v<DebugConsole>);
static_assert(!std::is_move_constructible_v<DebugConsole>);
static_assert(!std::is_move_assignable_v<DebugConsole>);
void LogToConsole(const std::string&) {}
NORMALIZE
DebugConsole::DebugConsole() : m_Commands{}, m_InputBuffer{}, m_IsVisible{false}, m_IsBuiltinsRegistered{false} {}
REGISTER
EXECUTE
struct Lifetime {
 bool* alive;
 explicit Lifetime(bool* p) : alive(p) { *alive = true; }
 ~Lifetime() { *alive = false; }
};
int main() {
 DebugConsole console;
 int observed = 0;
 console.RegisterCommand("counter", [n = 0, &observed](const DebugConsole::CommandArgs&) mutable { observed = ++n; });
 console.Execute("counter"); console.Execute("counter");
 if (observed != 2) return 1;
 bool alive = false, alive_during_replacement = false;
 int new_calls = 0;
 console.RegisterCommand("replace", [holder = std::make_shared<Lifetime>(&alive), &console, &alive, &alive_during_replacement, &new_calls](const DebugConsole::CommandArgs&) {
  (void)holder;
  bool* alive_ptr = &alive; bool* result = &alive_during_replacement; int* calls = &new_calls;
  DebugConsole* owner = &console;
  owner->RegisterCommand("replace", [calls](const DebugConsole::CommandArgs&) { ++*calls; });
  *result = *alive_ptr;
 });
 console.Execute("replace");
 if (!alive_during_replacement || alive || new_calls != 0) return 2;
 console.Execute("replace");
 if (new_calls != 1) return 3;
 return 0;
}
'''
for marker, signature in [('NORMALIZE','std::string NormalizeCommandName('),('REGISTER','void DebugConsole::RegisterCommand('),('EXECUTE','void DebugConsole::Execute(')]:
    program = program.replace(marker, function(signature))
vswhere = Path(os.environ['ProgramFiles(x86)']) / 'Microsoft Visual Studio/Installer/vswhere.exe'
installation = subprocess.check_output([str(vswhere), '-latest', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath'], text=True).strip()
vcvars = Path(installation) / 'VC/Auxiliary/Build/vcvars64.bat'
with tempfile.TemporaryDirectory(prefix='console_rebind_', dir=root) as folder:
    temp = Path(folder)
    (temp / 'test.cpp').write_text(program, encoding='utf-8-sig')
    for name, flags in [('unoptimized', '/Od'), ('optimized', '/O2')]:
        batch = temp / 'build.cmd'
        batch.write_text(f'@call "{vcvars}" >nul\n@cl /nologo /EHsc /std:c++20 /W4 /WX {flags} /I"{src}" /Fe:test.exe test.cpp\n@exit /b %errorlevel%\n', encoding='ascii')
        subprocess.run(['cmd.exe', '/d', '/c', str(batch)], cwd=temp, check=True)
        subprocess.run([str(temp / 'test.exe')], cwd=root, check=True)
        print(f'{name}: rebind and stateful handler passed')
