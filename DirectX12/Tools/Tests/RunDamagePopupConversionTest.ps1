$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\10_Object\10_MeshObject\00_Character\Character.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('int DamageForPopup(')
$end = $source.IndexOf("`n`t}", $begin)
if ($begin -lt 0 -or $end -lt 0) { throw 'Damage conversion not found' }
$prefix = @'
#include <algorithm>
#include <cmath>
#include <limits>
'@
$test = @'
int main() {
 const auto max = (std::numeric_limits<int>::max)();
 const auto min = (std::numeric_limits<int>::min)();
 const auto inf = std::numeric_limits<float>::infinity();
 const auto nan = std::numeric_limits<float>::quiet_NaN();
 if (DamageForPopup(12.9f) != 12 || DamageForPopup(-12.9f) != -12) return 1;
 if (DamageForPopup(0.0f) != 0 || DamageForPopup(-0.0f) != 0) return 2;
 if (DamageForPopup((std::numeric_limits<float>::max)()) != max) return 3;
 if (DamageForPopup(-(std::numeric_limits<float>::max)()) != min) return 4;
 if (DamageForPopup(inf) != 0 || DamageForPopup(-inf) != 0 || DamageForPopup(nan) != 0) return 5;
 if (DamageForPopup(2147483520.0f) != 2147483520 || DamageForPopup(-2147483648.0f) != min) return 6;
 return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-popup-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin, $end - $begin + 3) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
$vcvars = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $batch = Join-Path $temp ($config + '.cmd')
    $exe = Join-Path $temp ($config + '.exe')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /W4 $flags /Fe`"$exe`" test.cpp`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config popup conversion test passed"
}
