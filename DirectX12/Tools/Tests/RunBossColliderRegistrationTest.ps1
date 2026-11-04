$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\10_Object\10_MeshObject\00_Character\20_Boss\Boss.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('ChangeState(BossState::eID::Idle);')
$end = $source.IndexOf("`n}", $begin)
if ($begin -lt 0 -or $end -lt 0) { throw 'Boss registration fragment not found' }
$prefix = @'
#include <algorithm>
#include <stdexcept>
#include <vector>
struct CollisionDetector {
 std::vector<int*> colliders{}; int calls{}; int fail_at{-1};
 void RegisterCollider(int& collider) {
  if (calls++ == fail_at) throw std::bad_alloc{};
  colliders.push_back(&collider);
 }
 void UnregisterCollider(int* collider) noexcept {
  colliders.erase(std::remove(colliders.begin(), colliders.end(), collider), colliders.end());
 }
} detector;
bool has_detector = true;
struct ServiceLocator { template<class T> static T* Get() { return has_detector ? &detector : nullptr; } };
namespace BossState { enum class eID { Idle }; }
bool throw_on_change{};
void ChangeState(BossState::eID) { if (throw_on_change) throw std::bad_alloc{}; }
int m_LaserCollider{}, m_ShoutCollider{}, m_JumpOnlyCollider{}, other{};
void register_fragment() {
'@
$test = @'
}
int main() {
 detector.colliders = {&other};
 throw_on_change = true;
 try { register_fragment(); return 5; } catch (const std::bad_alloc&) {}
 if (detector.colliders.size() != 1 || detector.colliders[0] != &other) return 6;
 throw_on_change = false;
 for (int failure = 0; failure < 3; ++failure) {
  detector.colliders = {&other}; detector.calls = 0; detector.fail_at = failure;
  try { register_fragment(); return 1; } catch (const std::bad_alloc&) {}
  if (detector.colliders.size() != 1 || detector.colliders[0] != &other) return 2;
 }
 detector.calls = 0; detector.fail_at = -1; register_fragment();
 if (detector.colliders.size() != 4) return 3;
 has_detector = false; register_fragment();
 return detector.colliders.size() == 4 ? 0 : 4;
}
'@
$temp = Join-Path $env:TEMP ('senzan-boss-collider-' + [guid]::NewGuid().ToString('N'))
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
    Write-Output "$config boss collider registration test passed"
}
