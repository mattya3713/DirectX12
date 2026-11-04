$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\00_Scene\10_Main\MainScene.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('m_LevelPrimitiveInstances.push_back(std::move(instance));')
$end = $source.IndexOf("`n`t}", $begin)
if ($begin -lt 0 -or $end -lt 0) { throw 'Level registration fragment not found' }
$prefix = @'
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>
struct Instance { std::unique_ptr<int> Collider; };
struct CollisionDetector {
 int* registered{}; bool fail{};
 void RegisterCollider(int& value) { if (fail) throw std::bad_alloc{}; registered = &value; }
} detector;
bool has_detector = true;
struct ServiceLocator { template<class T> static T* Get() { return has_detector ? &detector : nullptr; } };
struct Container {
 std::vector<std::unique_ptr<Instance>> data; bool fail{};
 void push_back(std::unique_ptr<Instance>&& item) { if (fail) throw std::bad_alloc{}; data.push_back(std::move(item)); }
 const std::unique_ptr<Instance>& back() const { return data.back(); }
} m_LevelPrimitiveInstances;
void add(std::unique_ptr<Instance> instance) {
'@
$test = @'
}
std::unique_ptr<Instance> make_instance(bool collider) {
 auto instance = std::make_unique<Instance>();
 if (collider) instance->Collider = std::make_unique<int>(123);
 return instance;
}
int main() {
 m_LevelPrimitiveInstances.fail = true;
 try { add(make_instance(true)); return 1; } catch (const std::bad_alloc&) {}
 if (detector.registered || !m_LevelPrimitiveInstances.data.empty()) return 2;
 m_LevelPrimitiveInstances.fail = false; detector.fail = true;
 try { add(make_instance(true)); return 3; } catch (const std::bad_alloc&) {}
 if (detector.registered || m_LevelPrimitiveInstances.data.size() != 1 || !m_LevelPrimitiveInstances.back()->Collider) return 4;
 detector.fail = false; add(make_instance(true));
 if (detector.registered != m_LevelPrimitiveInstances.back()->Collider.get()) return 5;
 add(make_instance(false));
 has_detector = false; add(make_instance(true));
 return m_LevelPrimitiveInstances.data.size() == 4 ? 0 : 6;
}
'@
$temp = Join-Path $env:TEMP ('senzan-level-collider-' + [guid]::NewGuid().ToString('N'))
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
    Write-Output "$config level collider registration test passed"
}
