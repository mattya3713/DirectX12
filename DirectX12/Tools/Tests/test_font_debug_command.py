from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
src = root / 'DirectX12/SourceCode'
console = (src / '99_Utility/Debug/Imgui/DebugConsole.cpp').read_text(encoding='utf-8-sig')
renderer = (src / '10_Ggraphic/20_Render/Sprite/TextRenderer.cpp').read_text(encoding='utf-8-sig')

def function(text, signature):
    start = text.index(signature)
    opening = text.index('{', start)
    depth = 0
    for i in range(opening, len(text)):
        depth += (text[i] == '{') - (text[i] == '}')
        if depth == 0:
            return text[start:i + 1]
    raise ValueError('function body is incomplete')

start = renderer.index('p_console->RegisterCommand("font",')
end = renderer.index('\n\t});', start) + len('\n\t});')
registration = renderer[start:end]
program = r'''
#include <algorithm>
#include <cctype>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
class DebugConsole {
public:
 using CommandArgs = std::vector<std::string>;
 using CommandHandler = std::function<void(const CommandArgs&)>;
 std::unordered_map<std::string, std::shared_ptr<CommandHandler>> m_Commands;
 void RegisterCommand(const std::string& n, CommandHandler f) { m_Commands[n] = std::make_shared<CommandHandler>(f); }
 void Execute(const std::string& Line);
};
void LogToConsole(const std::string&) {}
namespace FontRegistry {
 std::string last;
 int Resolve(const std::string& name) { last = name; return name == "jp" ? 42 : -1; }
}
namespace TextRenderer {
 int active = 7;
 void SetActiveFont(int id) { active = id; }
}
NORMALIZE
EXECUTE
int main() {
 DebugConsole console; DebugConsole* p_console = &console;
 REGISTRATION
 console.Execute("font");
 if (TextRenderer::active != 7 || !FontRegistry::last.empty()) return 1;
 console.Execute("FoNt   jp");
 if (TextRenderer::active != 42 || FontRegistry::last != "jp") return 2;
 console.Execute("font missing");
 if (TextRenderer::active != -1 || FontRegistry::last != "missing") return 3;
 return 0;
}
'''.replace('NORMALIZE', function(console, 'std::string NormalizeCommandName('))
program = program.replace('EXECUTE', function(console, 'void DebugConsole::Execute(')).replace('REGISTRATION', registration)
vswhere = Path(os.environ['ProgramFiles(x86)']) / 'Microsoft Visual Studio/Installer/vswhere.exe'
installation = subprocess.check_output([str(vswhere), '-latest', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath'], text=True).strip()
vcvars = Path(installation) / 'VC/Auxiliary/Build/vcvars64.bat'
with tempfile.TemporaryDirectory(prefix='font_command_test_', dir=root) as folder:
    temp = Path(folder)
    (temp / 'test.cpp').write_text(program, encoding='utf-8-sig')
    for name, flags in [('unoptimized', '/Od'), ('optimized', '/O2')]:
        batch = temp / 'build.cmd'
        batch.write_text(f'@call "{vcvars}" >nul\n@cl /nologo /EHsc /std:c++20 /W4 /WX {flags} /Fe:test.exe test.cpp\n@exit /b %errorlevel%\n', encoding='ascii')
        subprocess.run(['cmd.exe', '/d', '/c', str(batch)], cwd=temp, check=True)
        subprocess.run([str(temp / 'test.exe')], cwd=root, check=True)
        print(f'{name}: font command checks passed')
