$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\50_Input\XInput\XInput.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('bool XInput::IsStickInput(')
if ($begin -lt 0) { throw 'Stick input method not found' }
$prefix = @'
#include <DirectXMath.h>
constexpr float STICK_THRESHOLD = 0.15f;
class XInput { public: enum class StickState { None = -1, Up, Down, Left, Right }; bool IsStickInput(const DirectX::XMFLOAT2&, StickState&); };
'@
$test = @'
int main() {
    XInput input{}; XInput::StickState state = XInput::StickState::Right;
    if (input.IsStickInput({-0.5f, 0.0f}, state) || state != XInput::StickState::None) return 1;
    if (!input.IsStickInput({-1.0f, 0.0f}, state) || state != XInput::StickState::Left) return 2;
    if (input.IsStickInput({0.0f, 0.0f}, state) || state != XInput::StickState::None) return 3;
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-stick-' + [guid]::NewGuid().ToString('N'))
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
    Write-Output "$config stick state test passed"
}
