$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\10_Object\10_MeshObject\00_Character\00_Player\Player.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('SetFootMatchedStopEnabled(true);')
$end = $source.IndexOf("`n}", $begin)
if ($begin -lt 0 -or $end -lt 0) { throw 'Player initialization fragment not found' }
$prefix = @'
#include <stdexcept>
namespace PlayerState { enum class eID { Idle }; }
struct CollisionDetector { int count{}; void RegisterCollider(int&) { ++count; } } detector;
bool has_detector = true;
struct ServiceLocator { template<class T> static T* Get() { return has_detector ? &detector : nullptr; } };
bool throw_on_change{}; int m_ParryCollider{};
void SetFootMatchedStopEnabled(bool) {}
void ChangeState(PlayerState::eID) { if (throw_on_change) throw std::runtime_error("failure"); }
void construct_fragment() {
'@
$test = @'
}
int main() {
 throw_on_change = true;
 try { construct_fragment(); return 1; } catch (const std::runtime_error&) {}
 if (detector.count != 0) return 2;
 throw_on_change = false; construct_fragment();
 if (detector.count != 1) return 3;
 has_detector = false; construct_fragment();
 return detector.count == 1 ? 0 : 4;
}
'@
$temp = Join-Path $env:TEMP ('senzan-player-collider-' + [guid]::NewGuid().ToString('N'))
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
    Write-Output "$config player collider registration test passed"
}
