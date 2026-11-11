$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\50_Input\XInput\XInput.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('bool XInput::IsStickInput(')
$updateBegin = $source.IndexOf('bool XInput::Update()')
$updateEnd = $source.IndexOf('void XInput::EndProc()', $updateBegin)
if ($begin -lt 0 -or $updateBegin -lt 0 -or $updateEnd -le $updateBegin) { throw 'Stick input or update method not found' }
$prefix = @'
#include <DirectXMath.h>
class XInput {
public:
    enum class StickState { None = -1, Up, Down, Left, Right };
    DirectX::XMFLOAT2 m_State{}, m_PastState{}, next{};
    StickState m_LStickState = StickState::None, m_RStickState = StickState::None;
    StickState m_PastLStickState = StickState::None, m_PastRStickState = StickState::None;
    bool connected = true;
    bool IsStickInput(const DirectX::XMFLOAT2&, StickState&);
    bool Update();
    void EndProc() {}
    bool UpdateStatus() { if (!connected) { m_State = {}; m_LStickState = m_RStickState = StickState::None; return false; } m_State = next; return true; }
    DirectX::XMFLOAT2 GetLStickDirection() { return m_State; }
    DirectX::XMFLOAT2 GetRStickDirection() { return {}; }
};
'@
$test = @'
int main() {
    XInput input{}; XInput::StickState state = XInput::StickState::Right;
    if (input.IsStickInput({-0.5f, 0.0f}, state) || state != XInput::StickState::None) return 1;
    if (!input.IsStickInput({-1.0f, 0.0f}, state) || state != XInput::StickState::Left) return 2;
    if (input.IsStickInput({0.0f, 0.0f}, state) || state != XInput::StickState::None) return 3;
    input.next = {-1.0f, 0.0f};
    if (!input.Update() || input.m_LStickState != XInput::StickState::Left || input.m_PastLStickState != XInput::StickState::None) return 4;
    input.next = {1.0f, 0.0f};
    if (!input.Update() || input.m_LStickState != XInput::StickState::Right || input.m_PastLStickState != XInput::StickState::Left) return 5;
    input.connected = false;
    if (input.Update() || input.m_LStickState != XInput::StickState::None || input.m_PastLStickState != XInput::StickState::Right) return 6;
    if (input.IsStickInput({0.707f, -0.707f}, state) || state != XInput::StickState::None) return 7;
    if (!input.IsStickInput({0.707f, 0.708f}, state) || state != XInput::StickState::Up) return 8;
    if (!input.IsStickInput({-0.707f, -0.708f}, state) || state != XInput::StickState::Down) return 9;
    if (!input.IsStickInput({0.708f, 1.0f}, state) || state != XInput::StickState::Right) return 10;
    if (!input.IsStickInput({-0.708f, -1.0f}, state) || state != XInput::StickState::Left) return 11;
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-stick-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($updateBegin, $updateEnd - $updateBegin) + "`r`n" + $source.Substring($begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config stick state test passed"
}
