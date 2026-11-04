$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$path = Join-Path $project 'SourceCode\00_Game\10_Object\10_MeshObject\00_Character\00_Player\State\20_Combat\Combat.h'
$source = [IO.File]::ReadAllText($path, [Text.Encoding]::UTF8)
$begin = $source.IndexOf('struct ColliderWindow')
$class = $source.IndexOf('class Combat : public PlayerStateBase', $begin)
$end = $source.LastIndexOf('/**********************************************************************************', $class)
if ($begin -lt 0 -or $class -lt 0 -or $end -le $begin) { throw 'Sword trace definitions not found' }
$prefix = @'
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
struct CapsuleCollider { static constexpr std::size_t MAXIMUM_TRACE_SAMPLES = 64; };
namespace PlayerState {
'@
$test = @'
}
int main() {
 using PlayerState::ColliderWindow;
 using PlayerState::SwordTraceTimeSample;
 using PlayerState::BuildSwordTraceTimeSamples;
 std::array<ColliderWindow, 2> windows{{{0.1f, 0.2f}, {0.5f, 0.1f}}};
 std::array<SwordTraceTimeSample, 64> out{};
 size_t count = 999;
 if (!BuildSwordTraceTimeSamples(windows, 0.0f, 1.0f, 1.0f, out, count) || count < 4 || count > out.size()) return 1;
 bool seen[2]{};
 for (size_t i = 0; i < count; ++i) {
   const auto& s = out[i];
   if (s.WindowIndex >= windows.size()) return 2;
   const auto& w = windows[s.WindowIndex];
   if (s.StateSeconds < w.Start || s.StateSeconds >= w.Start + w.Duration) return 3;
   if (s.FrameFraction < 0.0f || s.FrameFraction > 1.0f) return 4;
   if (i && s.StateSeconds < out[i-1].StateSeconds) return 5;
   seen[s.WindowIndex] = true;
 }
 if (!seen[0] || !seen[1]) return 6;
 std::array<SwordTraceTimeSample, 3> small{};
 if (BuildSwordTraceTimeSamples(windows, 0.0f, 1.0f, 1.0f, small, count) || count != 0) return 7;
 if (!BuildSwordTraceTimeSamples(windows, 1.0f, 2.0f, 1.0f, out, count) || count != 0) return 8;
 if (BuildSwordTraceTimeSamples(windows, 2.0f, 1.0f, 1.0f, out, count) || count != 0) return 9;
 windows[1].Start = 0.2f;
 if (BuildSwordTraceTimeSamples(windows, 0.0f, 1.0f, 1.0f, out, count) || count != 0) return 10;
 return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-trace-times-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config sword trace times passed"
}
