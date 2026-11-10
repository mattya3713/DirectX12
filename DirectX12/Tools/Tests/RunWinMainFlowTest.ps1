$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\00_GameLoop\WinMain.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('INT WINAPI WinMain(')
if ($begin -lt 0) { throw 'WinMain not found' }
$prefix = @'
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
using INT = int;
using HINSTANCE = void*;
using PSTR = char*;
using DWORD = unsigned long;
#define WINAPI
#define MAX_PATH 260
#define MAXDWORD 0xffffffffUL
#define SUCCEEDED(x) ((x) >= 0)
constexpr int WND_W = 1280, WND_H = 720;
int initResult = 0, createResult = 0, loopResult = 0;
std::vector<std::string> events;
DWORD GetModuleFileNameW(void*, wchar_t*, DWORD) { return 0; }
namespace Diagnostics { void InstallCrashDumpHandler() {} }
struct Main {
    ~Main() { events.emplace_back("destroy"); }
    int InitWindow(HINSTANCE, int, int, int, int) { events.emplace_back("window"); return initResult; }
    int Create() { events.emplace_back("create"); return createResult; }
    int Loop() { events.emplace_back("loop"); return loopResult; }
    void Release() { events.emplace_back("release"); }
};
'@
$test = @'
int main() {
    initResult = -1; createResult = 0;
    if (WinMain(nullptr, nullptr, nullptr, 0) != 1 || events != std::vector<std::string>{"window", "release", "destroy"}) return 1;
    events.clear(); initResult = 0; createResult = -1;
    if (WinMain(nullptr, nullptr, nullptr, 0) != 1 || events != std::vector<std::string>{"window", "create", "release", "destroy"}) return 2;
    events.clear(); createResult = 0; loopResult = 7;
    if (WinMain(nullptr, nullptr, nullptr, 0) != 7 || events != std::vector<std::string>{"window", "create", "loop", "release", "destroy"}) return 3;
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-winmain-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $exe = Join-Path $temp ($config + '.exe')
    $batch = Join-Path $temp ($config + '.cmd')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /W3 $flags /Fe`"$exe`" test.cpp /link /SUBSYSTEM:CONSOLE`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config WinMain flow test passed"
}
