$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$base = Join-Path $project 'SourceCode\20_Resource\ResourceManager\MeshManager'
$source = [IO.File]::ReadAllText((Join-Path $base 'MeshManager.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('namespace {')
if ($begin -lt 0) { throw 'MeshManager implementation not found' }
$header = (Join-Path $base 'MeshManager.h').Replace('\', '/')
$prefix = @'
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <utility>
#include <string>
#include <vector>
#undef _ASSERT_EXPR
#define _ASSERT_EXPR(condition, message) ((void)0)
class DirectX12 {};
class PMDRenderer {};
class PMDActor {
public:
 static inline int attempts = 0;
 static inline bool fail = false;
 PMDActor(const char*, PMDRenderer&) : Serial(++attempts) {
    if (fail) throw std::runtime_error("mesh load failed");
 }
 const int Serial;
};
#include "HEADER_PATH"
class ServiceLocator {
public:
 static MeshManager* manager;
 template<class T> static T* Get() noexcept { return manager; }
};
MeshManager* ServiceLocator::manager = nullptr;
namespace MyString {
 std::string WStringToString(const std::wstring& text) { std::string out; for (wchar_t c : text) out.push_back(static_cast<char>(c)); return out; }
 std::wstring StringToWString(const std::string& text) { return {text.begin(), text.end()}; }
}
'@.Replace('HEADER_PATH', $header)
$test = @'
int main() {
 DirectX12 dx; PMDRenderer renderer;
 if (MeshManager::LoadPMDMesh(dx, renderer)) return 1;
 if (MeshManager::GetPMDMesh("test") != nullptr) return 2;
 if (!MeshManager::GetPMDMeshList().empty()) return 3;
 MeshManager manager;
 ServiceLocator::manager = &manager;
 std::filesystem::create_directories("In/folder.pmd");
 std::ofstream("In/test.pmd").put('x');
 std::ofstream("In/ignore.txt").put('x');
 if (!MeshManager::LoadPMDMesh(dx, renderer)) return 4;
 if (!MeshManager::GetPMDMesh("test")) return 5;
 const auto names = MeshManager::GetPMDMeshList();
 if (names.size() != 1 || names[0] != "test") return 6;
 if (PMDActor::attempts != 1) return 8;
 const int first_serial = MeshManager::GetPMDMesh("test")->Serial;
 if (!MeshManager::LoadPMDMesh(dx, renderer) || PMDActor::attempts != 2) return 9;
 PMDActor* const reloaded = MeshManager::GetPMDMesh("test");
 if (!reloaded || reloaded->Serial == first_serial || MeshManager::GetPMDMeshList() != names) return 10;
 PMDActor::fail = true;
 if (MeshManager::LoadPMDMesh(dx, renderer) || PMDActor::attempts != 3 ||
     MeshManager::GetPMDMesh("test") != reloaded || MeshManager::GetPMDMeshList() != names) return 11;
 ServiceLocator::manager = nullptr;
 if (MeshManager::GetPMDMesh("test") != nullptr || !MeshManager::GetPMDMeshList().empty()) return 7;
 return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-mesh-service-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
$vcvars = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $batch = Join-Path $temp ($config + '.cmd')
    $exe = Join-Path $temp ($config + '.exe')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /W4 /WX $flags /Fe`"$exe`" test.cpp`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Push-Location $temp
    try { & $exe; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE } }
    finally { Pop-Location }
    Write-Output "$config mesh service test passed"
}
