$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\50_Input\KeyInput\KeyInput.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('KeyInput::KeyInput()')
if ($begin -lt 0) { throw 'Key input implementation not found' }
$prefix = @'
#include <vector>
#include <cstring>
using BYTE = unsigned char;
BYTE keyboard[256]{};
bool readOk = true;
bool GetKeyboardState(BYTE* destination) { if (!readOk) { std::memset(destination, 0, sizeof(keyboard)); return false; } std::memcpy(destination, keyboard, sizeof(keyboard)); return true; }
class KeyInput {
public:
    KeyInput();
    static void Update() noexcept;
    static bool IsKeyPress(int Key) noexcept;
    static bool IsKeyPress(const std::vector<int>& KeyList) noexcept;
    static bool IsKeyDown(int Key) noexcept;
    static bool IsKeyDown(const std::vector<int>& KeyList) noexcept;
    static bool IsKeyUp(int Key) noexcept;
    static bool IsKeyRepeat(int Key) noexcept;
    static bool IsKeyRepeat(const std::vector<int>& KeyList) noexcept;
private:
    static constexpr int KEY_MAX = 256;
    BYTE m_NowKeyState[KEY_MAX];
    BYTE m_OldKeyState[KEY_MAX];
};
KeyInput* instance = nullptr;
struct ServiceLocator { template<class T> static T* Get() { return instance; } };
'@
$test = @'
int main() {
    KeyInput input{}; instance = &input;
    KeyInput::Update();
    if (KeyInput::IsKeyPress(65) || KeyInput::IsKeyDown(65)) return 1;
    keyboard[65] = 0x80;
    KeyInput::Update();
    if (!KeyInput::IsKeyPress(65) || !KeyInput::IsKeyDown(65) || KeyInput::IsKeyRepeat(65)) return 2;
    KeyInput::Update();
    if (KeyInput::IsKeyDown(65) || !KeyInput::IsKeyRepeat(65)) return 3;
    keyboard[66] = 0x80;
    KeyInput::Update();
    if (!KeyInput::IsKeyDown(std::vector<int>{65, 66}) || KeyInput::IsKeyDown(std::vector<int>{66, 65})) return 4;
    keyboard[65] = 0;
    KeyInput::Update();
    if (!KeyInput::IsKeyUp(65) || KeyInput::IsKeyPress(65) || !KeyInput::IsKeyPress(66)) return 5;
    readOk = false;
    KeyInput::Update();
    if (!KeyInput::IsKeyRepeat(66) || KeyInput::IsKeyDown(66) || !KeyInput::IsKeyPress(66) || KeyInput::IsKeyUp(65)) return 6;
    instance = nullptr;
    KeyInput::Update();
    return KeyInput::IsKeyPress(66) ? 7 : 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-key-state-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $exe = Join-Path $temp ($config + '.exe')
    $batch = Join-Path $temp ($config + '.cmd')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /W4 $flags /Fe`"$exe`" test.cpp`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config key state test passed"
}
