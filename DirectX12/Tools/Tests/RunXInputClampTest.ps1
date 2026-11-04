$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\50_Input\XInput\XInput.cpp'), [Text.Encoding]::UTF8)
$left = $source.IndexOf('const DirectX::XMFLOAT2 XInput::GetLThumb_Clamp()')
$leftEnd = $source.IndexOf('const float XInput::GetLThumbX_Clamp()', $left)
$right = $source.IndexOf('const DirectX::XMFLOAT2 XInput::GetRThumb_Clamp()')
$rightEnd = $source.IndexOf('const float XInput::GetRThumbX_Clamp()', $right)
$helper = $source.IndexOf('DirectX::XMFLOAT2 ClampThumb(')
$helperEnd = $source.IndexOf('XInput::XInput(', $helper)
if ($left -lt 0 -or $leftEnd -le $left -or $right -lt 0 -or $rightEnd -le $right -or $helper -lt 0 -or $helperEnd -le $helper) { throw 'Stick clamp methods not found' }
$prefix = @'
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
constexpr float DEADZONE = 7849.0f;
using SHORT = short;
class XInput {
public:
    static constexpr short THUMB_MAX = 32767;
    struct { struct { short sThumbLX, sThumbLY, sThumbRX, sThumbRY; } Gamepad; } m_State{};
    const DirectX::XMFLOAT2 GetLThumb_Clamp() const noexcept;
    const DirectX::XMFLOAT2 GetRThumb_Clamp() const noexcept;
};
'@
$test = @'
bool IsUnitOrLess(const DirectX::XMFLOAT2& value) { return value.x * value.x + value.y * value.y <= 1.00001f; }
int main() {
    XInput input{};
    if (input.GetLThumb_Clamp().x != 0 || input.GetRThumb_Clamp().x != 0) return 1;
    input.m_State.Gamepad.sThumbLX = 32767; input.m_State.Gamepad.sThumbLY = 32767;
    input.m_State.Gamepad.sThumbRX = -32768; input.m_State.Gamepad.sThumbRY = -32768;
    const auto left = input.GetLThumb_Clamp(); const auto right = input.GetRThumb_Clamp();
    if (!IsUnitOrLess(left) || !IsUnitOrLess(right) || left.x <= 0 || right.x >= 0) return 2;
    input.m_State.Gamepad.sThumbLX = 32767; input.m_State.Gamepad.sThumbLY = 0;
    if (std::abs(input.GetLThumb_Clamp().x - 1.0f) > 0.00001f) return 3;
    input.m_State.Gamepad.sThumbLX = 16000;
    if (std::abs(input.GetLThumb_Clamp().x - (16000.0f - DEADZONE) / (32767.0f - DEADZONE)) > 0.00001f) return 4;
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-stick-clamp-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`nnamespace {`r`n" + $source.Substring($helper, $helperEnd - $helper) + "`r`n" + $source.Substring($left, $leftEnd - $left) + "`r`n" + $source.Substring($right, $rightEnd - $right) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config stick clamp test passed"
}
