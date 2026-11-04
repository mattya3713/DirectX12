$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\00_Scene\Ex_Test\MotionCompare\PlayerAnimationProbeScene.h'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('class BufferedProbeLogs final')
$end = $source.IndexOf('public:', $source.IndexOf('std::ofstream m_Realtime;', $begin))
if ($begin -lt 0 -or $end -le $begin) { throw 'Buffered logs class not found' }
$prefix = @'
#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <cstdio>
'@
$test = @'
std::string Read(const std::filesystem::path& path) {
    std::ifstream file(path);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
int main() {
    const std::filesystem::path dir = L"logs";
    std::filesystem::create_directory(dir);
    using Target = BufferedProbeLogs::eTarget;
    {
        BufferedProbeLogs logs(dir, false);
        logs.Stream(Target::States) << "first\n";
        logs.Check(Target::States);
        logs.Stream(Target::FeetWorld) << "feet\n";
        logs.Stream(Target::GameplayCamera) << "camera\n";
        logs.Finish();
        logs.Finish();
    }
    if (Read(dir / "states.csv") != "first\n" || Read(dir / "feet_world.csv") != "feet\n" ||
        Read(dir / "gameplay_camera.csv") != "camera\n" || std::filesystem::exists(dir / "realtime.csv")) return 2;
    {
        BufferedProbeLogs logs(dir, true);
        logs.Stream(Target::States) << "second\n";
        logs.Stream(Target::Realtime) << "time\n";
        logs.Check(Target::Realtime);
    }
    if (Read(dir / "states.csv") != "first\nsecond\n" || Read(dir / "realtime.csv") != "time\n") return 3;
    try { BufferedProbeLogs logs(dir / "missing", false); return 4; } catch (const std::runtime_error&) {}
    {
        BufferedProbeLogs logs(dir, false);
        logs.Stream(Target::FeetWorld) << "after-error\n";
        logs.Stream(Target::States).setstate(std::ios::badbit);
        try { logs.Finish(); return 5; } catch (const std::runtime_error&) {}
    }
    if (Read(dir / "feet_world.csv") != "feet\nafter-error\n") return 6;
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-probelogs-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    $runDir = Join-Path $temp $config
    New-Item -ItemType Directory -Path $runDir | Out-Null
    Push-Location $runDir
    try { & $exe; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE } }
    finally { Pop-Location }
    Write-Output "$config buffered logs test passed"
}
