$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\90_Legacy\PMD\PMDActor.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('void PMDActor::InitializeBoneNodeTable()')
$end = $source.IndexOf('void PMDActor::LoadVMDFile(', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'PMD bone initialization not found' }
$prefix = @'
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>
namespace DirectX { struct XMFLOAT3 { float x, y, z; }; struct XMMATRIX { int value; }; XMMATRIX XMMatrixIdentity() { return {42}; } }
namespace Model { struct Bone { std::string Name; DirectX::XMFLOAT3 Position{}; std::uint32_t ParentBoneIndex; }; }
struct BoneNode { int BoneIndex = 0; DirectX::XMFLOAT3 StartPos{}; std::vector<BoneNode*> Children; };
class PMDActor {
public:
    struct { std::vector<Model::Bone> Bones; } m_ModelData;
    std::map<std::string, BoneNode> m_BoneNodeTable;
    std::vector<DirectX::XMMATRIX> m_BoneMatrix;
    void InitializeBoneNodeTable();
};
'@
$test = @'
int main() {
    PMDActor actor;
    actor.m_ModelData.Bones = {{"root", {}, 0xffffffffu}, {"child", {}, 0}, {"other", {}, 999}};
    actor.InitializeBoneNodeTable();
    if (actor.m_BoneNodeTable.size() != 3 || actor.m_BoneMatrix.size() != 3 ||
        actor.m_BoneNodeTable.at("root").Children.size() != 1 ||
        actor.m_BoneNodeTable.at("root").Children[0] != &actor.m_BoneNodeTable.at("child") ||
        actor.m_BoneMatrix[1].value != 42) return 1;
    PMDActor duplicate;
    duplicate.m_ModelData.Bones = {{"same", {}, 0xffffffffu}, {"same", {}, 0}};
    try { duplicate.InitializeBoneNodeTable(); return 2; } catch (const std::runtime_error&) {}
    if (!duplicate.m_BoneNodeTable.empty()) return 3;
    PMDActor cycle;
    cycle.m_ModelData.Bones = {{"a", {}, 1}, {"b", {}, 2}, {"c", {}, 0}};
    try { cycle.InitializeBoneNodeTable(); return 4; } catch (const std::runtime_error&) {}
    if (!cycle.m_BoneNodeTable.empty()) return 5;
    PMDActor self;
    self.m_ModelData.Bones = {{"a", {}, 0}};
    try { self.InitializeBoneNodeTable(); return 6; } catch (const std::runtime_error&) {}
    return self.m_BoneNodeTable.empty() ? 0 : 7;
}
'@
$temp = Join-Path $env:TEMP ('senzan-pmd-hierarchy-' + [guid]::NewGuid().ToString('N'))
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
    & $exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config PMD bone hierarchy test passed"
}
