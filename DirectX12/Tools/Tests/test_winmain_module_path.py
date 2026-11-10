from pathlib import Path
import os
import subprocess
import tempfile
src=Path('DirectX12/SourceCode/00_Game/00_GameLoop/WinMain.cpp').read_text(encoding='utf-8-sig')
start=src.index('\tstd::vector<wchar_t> executable_path')
end=src.index('\n\t// 未処理例外', start)
body=src[start:end]
prefix=r'''#define NOMINMAX
#include <windows.h>
#include <filesystem>
#include <vector>
#include <string>
#include <cwchar>
#include <cstdio>
std::wstring mock_path;
int calls = 0;
bool fail_api = false;
DWORD WINAPI FakeModuleFileName(HMODULE, LPWSTR out, DWORD capacity) {
 ++calls;
 if (fail_api) return 0;
 if (mock_path.size() >= capacity) { std::wmemcpy(out,mock_path.data(),capacity-1); out[capacity-1]=0; return capacity; }
 std::wmemcpy(out,mock_path.c_str(),mock_path.size()+1); return static_cast<DWORD>(mock_path.size());
}
#define GetModuleFileNameW FakeModuleFileName
void ApplyPath() {
'''
suffix=r'''
}
int main() {
 const auto original=std::filesystem::current_path();
 auto parent=original / ".ai-project";
 std::filesystem::current_path(original);
 mock_path=(parent / "game.exe").wstring(); calls=0; ApplyPath();
 if (std::filesystem::current_path()!=parent || calls!=1) return 1;
 std::filesystem::current_path(original);
 mock_path=(parent / (std::wstring(MAX_PATH*2,L'a')+L".exe")).wstring(); calls=0; ApplyPath();
 if (std::filesystem::current_path()!=parent || calls<2) return 2;
 std::filesystem::current_path(original);
 fail_api=true; calls=0; ApplyPath();
 if (std::filesystem::current_path()!=original || calls!=1) return 3;
 return 0;
}
'''
vswhere = Path(os.environ['ProgramFiles(x86)']) / 'Microsoft Visual Studio/Installer/vswhere.exe'
installation = subprocess.check_output([str(vswhere), '-latest', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath'], text=True).strip()
vcvars = Path(installation) / 'VC/Auxiliary/Build/vcvars64.bat'
if not vcvars.is_file():
    raise RuntimeError('Visual C++ tools not found')
root = Path.cwd()
with tempfile.TemporaryDirectory(prefix='winmain_path_', dir=root / '.ai-project/technical/dispatch') as temporary:
    temp = Path(temporary)
    (temp / 'test.cpp').write_text(prefix + body + suffix, encoding='utf-8-sig')
    for name, flags in [('Debug', '/MDd /D_DEBUG /Od'), ('Optimized', '/MD /O2')]:
        batch = temp / 'build.cmd'
        batch.write_text(f'@call "{vcvars}" >nul\n@cl /nologo /EHsc /std:c++20 /W4 /WX {flags} /Fe:test.exe test.cpp\n@exit /b %errorlevel%\n', encoding='ascii')
        subprocess.run(['cmd.exe', '/d', '/c', str(batch)], cwd=temp, check=True)
        subprocess.run([str(temp / 'test.exe')], cwd=root, check=True)
        print(f'{name}: normal, long and failed module path passed')
