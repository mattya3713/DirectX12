$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\00_Scene\Ex_Test\MotionCompare\PlayerAnimationProbeScene.h'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('class CpuTraceRecorder final')
$end = $source.IndexOf('class BufferedProbeLogs final', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'CPU trace classes not found' }
$prefix = @'
#include <Windows.h>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
'@
$test = @'
int main() {
    {
        CpuTraceRecorder recorder(L"trace.csv");
        for (unsigned int i = 0; i < CpuTraceRecorder::kCapacity; ++i) {
            auto* record = recorder.Reserve("test", i);
            if (!record || record->EventIndex != i || record->SceneFrame != i || record->BeginTick != 0 || record->Frequency <= 0) return 1;
        }
        if (recorder.Reserve("overflow", 0) != nullptr) return 2;
        recorder.Finish();
        recorder.Finish();
        if (recorder.Reserve("late", 0) != nullptr) return 3;
    }
    std::ifstream input("trace.csv");
    const std::string csv((std::istreambuf_iterator<char>(input)), {});
    if (csv.find("event_index,stage,scene_frame") == std::string::npos ||
        csv.find("#rows=4096,capacity=4096,dropped=1,error=0") == std::string::npos) return 4;
    {
        CpuTraceScope disabled(nullptr, "disabled", 0);
        CpuTraceRecorder recorder(L"scope.csv");
        { CpuTraceScope scope(&recorder, "scope", 42); }
        recorder.Finish();
    }
    std::ifstream scopeInput("scope.csv");
    std::string header, row, summary;
    std::getline(scopeInput, header);
    std::getline(scopeInput, row);
    std::getline(scopeInput, summary);
    unsigned long long index = 99, beginCycles = 0, endCycles = 0;
    unsigned int frame = 0;
    long long beginTick = 0, endTick = 0, frequency = 0;
    int cyclesValid = 0;
    if (sscanf_s(row.c_str(), "%llu,scope,%u,%lld,%lld,%lld,%llu,%llu,%d", &index, &frame,
        &beginTick, &endTick, &frequency, &beginCycles, &endCycles, &cyclesValid) != 8) return 5;
    if (index != 0 || frame != 42 || beginTick <= 0 || endTick < beginTick || frequency <= 0 ||
        !cyclesValid || endCycles < beginCycles || summary != "#rows=1,capacity=4096,dropped=0,error=0") return 6;
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-cputrace-' + [guid]::NewGuid().ToString('N'))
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
    Push-Location $temp
    try { & $exe; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE } }
    finally { Pop-Location }
    Write-Output "$config CPU trace test passed"
}
