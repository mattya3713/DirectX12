$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\90_Legacy\PMD\PMDActor.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('m_MappedMatrices[0] = DirectX::XMMatrixRotationY(_angle);', $source.IndexOf('void PMDActor::CreateMaterialData()'))
$end = $source.IndexOf('void PMDActor::CreateMaterialAndTextureView()', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'PMD preview pose not found' }
$prefix = @'
#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <vector>
namespace DirectX {
    constexpr float XM_PIDIV2 = 1.5f;
    struct XMMATRIX { float value; };
    struct XMFLOAT3 { float x, y, z; };
    XMMATRIX operator*(XMMATRIX a, XMMATRIX b) { return {a.value + b.value}; }
    XMMATRIX XMMatrixIdentity() { return {0}; }
    XMMATRIX XMMatrixTranslation(float, float, float) { return {0}; }
    XMMATRIX XMMatrixRotationY(float value) { return {value}; }
    XMMATRIX XMMatrixRotationZ(float value) { return {value}; }
}
struct BoneNode { int BoneIndex = 0; DirectX::XMFLOAT3 StartPos{}; };
class PMDActor {
public:
    float _angle = 2.0f;
    std::map<std::string, BoneNode> m_BoneNodeTable;
    std::vector<DirectX::XMMATRIX> m_BoneMatrix;
    DirectX::XMMATRIX buffer[4]{};
    DirectX::XMMATRIX* m_MappedMatrices = buffer;
    int recursiveCalls = 0;
    void RecursiveMatrixMultipy(BoneNode*, DirectX::XMMATRIX) { ++recursiveCalls; }
    void ApplyPose();
};
void PMDActor::ApplyPose() {
'@
$test = @'
int main() {
    PMDActor actor;
    actor.ApplyPose();
    if (!actor.m_BoneNodeTable.empty() || actor.recursiveCalls || actor.buffer[0].value != 2.0f) return 1;
    actor.m_BoneMatrix.resize(2);
    actor.m_BoneNodeTable["左腕"].BoneIndex = 0;
    actor.m_BoneNodeTable["左ひじ"].BoneIndex = 1;
    actor.m_BoneNodeTable["センター"].BoneIndex = 0;
    actor.ApplyPose();
    if (actor.m_BoneMatrix[0].value != DirectX::XM_PIDIV2 || actor.m_BoneMatrix[1].value != -DirectX::XM_PIDIV2 ||
        actor.buffer[1].value != DirectX::XM_PIDIV2 || actor.recursiveCalls != 1) return 2;
    actor.m_BoneNodeTable["左腕"].BoneIndex = -1;
    actor.m_BoneNodeTable["左ひじ"].BoneIndex = 99;
    actor.m_BoneNodeTable["センター"].BoneIndex = 99;
    actor.ApplyPose();
    return actor.recursiveCalls == 1 ? 0 : 3;
}
'@
$temp = Join-Path $env:TEMP ('senzan-pmd-preview-' + [guid]::NewGuid().ToString('N'))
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
    Write-Output "$config PMD preview pose test passed"
}
