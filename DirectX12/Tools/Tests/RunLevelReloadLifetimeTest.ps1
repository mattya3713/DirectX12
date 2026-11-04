$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\00_Scene\10_Main\MainScene.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('void MainScene::LoadLevelFromJson(')
if ($begin -lt 0) { throw 'Level loading method not found' }
$end = $source.IndexOf('m_LevelPath.clear();', $begin)
if ($end -le $begin) { throw 'Level reset not found' }
$end += 'm_LevelPath.clear();'.Length
$prefix = @'
#include <filesystem>
#include <memory>
#include <vector>

bool waited = false;
int destroyedWithoutWait = 0;
class DirectX12 { public: void WaitForGPU() { waited = true; } };
DirectX12* availableDevice = nullptr;
class ServiceLocator { public: template<typename T> static T* Get() { return availableDevice; } };
struct Actor { ~Actor() { if (!waited) ++destroyedWithoutWait; } };
class MainScene {
public:
    std::vector<std::unique_ptr<Actor>> m_LevelActors;
    std::filesystem::path m_LevelPath;
    void LoadLevelFromJson(const std::filesystem::path& Path);
};
'@
$suffix = @'
int main() {
    MainScene scene{};
    DirectX12 device{};
    availableDevice = &device;
    scene.LoadLevelFromJson({});
    if (waited) return 1;
    scene.m_LevelActors.push_back(std::make_unique<Actor>());
    scene.LoadLevelFromJson({});
    if (!waited || !scene.m_LevelActors.empty() || destroyedWithoutWait != 0) return 2;
    waited = false;
    availableDevice = nullptr;
    scene.m_LevelActors.push_back(std::make_unique<Actor>());
    scene.m_LevelPath = L"old";
    scene.LoadLevelFromJson({});
    if (scene.m_LevelActors.empty() || scene.m_LevelPath != L"old") return 3;
    waited = true;
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-level-reload-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), $prefix + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n}`r`n" + $suffix, [Text.UTF8Encoding]::new($true))
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $exe = Join-Path $temp ($config + '.exe')
    $batch = Join-Path $temp ($config + '.cmd')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /W3 $flags /Fe`"$exe`" test.cpp`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config level reload lifetime test passed"
}
