$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\50_Input\XInput\XInput.cpp'), [Text.Encoding]::UTF8)
$helper = $source.IndexOf('float NormalizeStickAxis(')
$helperEnd = $source.IndexOf('DirectX::XMFLOAT2 ClampThumb(', $helper)
$begin = $source.IndexOf('const DirectX::XMFLOAT2 XInput::GetLStickDirection()')
$end = $source.IndexOf('const DirectX::XMFLOAT2 XInput::GetLThumb()', $begin)
if ($helper -lt 0 -or $helperEnd -le $helper -or $begin -lt 0 -or $end -le $begin) { throw 'Stick axis functions not found' }
$prefix = @'
#include <DirectXMath.h>
#include <cmath>
constexpr float DEADZONE = 7849.0f;
constexpr float INVERSE_RANGE = 1.0f / (32767.0f - DEADZONE);
class XInput {
public:
    DirectX::XMFLOAT2 left{}, right{};
    DirectX::XMFLOAT2 GetLThumb() const noexcept { return left; }
    DirectX::XMFLOAT2 GetRThumb() const noexcept { return right; }
    const DirectX::XMFLOAT2 GetLStickDirection() const noexcept;
    const DirectX::XMFLOAT2 GetRStickDirection() const noexcept;
};
'@
$test = @'
float Expected(float value) {
    float result = 0.0f;
    if (std::abs(value) > DEADZONE) {
        if (value > 0.0f) result = (value - DEADZONE) * INVERSE_RANGE;
        else result = (value + DEADZONE) * INVERSE_RANGE;
    }
    return result;
}
int main() {
    XInput input{};
    for (int value = -32768; value <= 32767; ++value) {
        input.left = {static_cast<float>(value), static_cast<float>(-1 - value)};
        input.right = {input.left.y, input.left.x};
        const auto left = input.GetLStickDirection(); const auto right = input.GetRStickDirection();
        if (left.x != Expected(input.left.x) || left.y != Expected(input.left.y) ||
            right.x != Expected(input.right.x) || right.y != Expected(input.right.y)) return 1;
    }
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-stick-axis-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($helper, $helperEnd - $helper) + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config stick axis test passed"
}
