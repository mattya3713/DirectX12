$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\90_Legacy\PMD\PMDActor.cpp'), [Text.Encoding]::UTF8)
$load = $source.IndexOf('void PMDActor::LoadVMDFile(')
$insert = $source.IndexOf('for (auto& f : Keyframes)', $load)
$sort = $source.IndexOf('for (auto& motion : m_MotionData)', $load)
$next = $source.IndexOf('for (auto& bonemotion : m_MotionData)', $sort)
if ($load -lt 0 -or $insert -lt $load -or $sort -le $insert -or $next -le $sort) { throw 'Motion sorting order not found' }
$prefix = @'
#include <algorithm>
#include <map>
#include <string>
#include <vector>
struct KeyFrame { unsigned int FrameNo; int Id; };
using MotionMap = std::map<std::string, std::vector<KeyFrame>>;
void Sort(MotionMap& m_MotionData) {
'@
$test = @'
}
int main() {
    MotionMap data;
    data["left"] = {{10, 0}, {2, 1}, {10, 2}, {0, 3}};
    data["right"] = {{4, 4}, {4, 5}};
    Sort(data);
    const int expected[] = {3, 1, 0, 2};
    for (int i = 0; i < 4; ++i) if (data["left"][i].Id != expected[i]) return 1;
    data["left"].push_back({2, 6});
    data["left"].push_back({1, 7});
    Sort(data);
    const int second[] = {3, 7, 1, 6, 0, 2};
    for (int i = 0; i < 6; ++i) if (data["left"][i].Id != second[i]) return 2;
    return data["right"][0].Id == 4 && data["right"][1].Id == 5 ? 0 : 3;
}
'@
$temp = Join-Path $env:TEMP ('senzan-pmd-sort-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($sort, $next - $sort) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config PMD motion sort test passed"
}
