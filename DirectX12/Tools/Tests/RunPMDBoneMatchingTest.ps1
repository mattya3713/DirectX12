$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\90_Legacy\PMD\PMDActor.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('void PMDActor::PlayAnimation()')
if ($begin -lt 0) { throw 'PMD motion update not found' }
$prefix = @'
#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <vector>
namespace DirectX {
    struct XMMATRIX { int value; };
    struct XMFLOAT3 { float x, y, z; };
    struct XMFLOAT2 { float x, y; };
    XMMATRIX operator*(XMMATRIX a, XMMATRIX b) { return {a.value + b.value}; }
    XMMATRIX XMMatrixIdentity() { return {0}; }
    XMMATRIX XMMatrixTranslation(float, float, float) { return {0}; }
    XMMATRIX XMMatrixRotationQuaternion(int q) { return {q}; }
    int XMQuaternionSlerp(int a, int, float) { return a; }
}
unsigned long timeGetTime() { return 1000; }
struct KeyFrame { unsigned int FrameNo; int Quaternion; DirectX::XMFLOAT2 p1{}, p2{}; };
struct BoneNode { int BoneIndex = 0; DirectX::XMFLOAT3 StartPos{}; };
class PMDActor {
public:
    unsigned long m_StartTime = 0;
    bool m_IsPlaying = false;
    std::vector<DirectX::XMMATRIX> m_BoneMatrix;
    std::map<std::string, BoneNode> m_BoneNodeTable;
    std::map<std::string, std::vector<KeyFrame>> m_MotionData;
    DirectX::XMMATRIX buffer[4]{};
    DirectX::XMMATRIX* m_MappedMatrices = buffer;
    int recursiveCalls = 0;
    float GetYFromXOnBezier(float x, const DirectX::XMFLOAT2&, const DirectX::XMFLOAT2&, unsigned char) { return x; }
    void RecursiveMatrixMultipy(BoneNode*, DirectX::XMMATRIX) { ++recursiveCalls; }
    void PlayAnimation();
    void MotionUpdate();
};
'@
$test = @'
int main() {
    PMDActor actor;
    actor.m_MotionData["unknown"].push_back({0, 9});
    actor.MotionUpdate();
    if (!actor.m_BoneNodeTable.empty() || actor.recursiveCalls != 0 || actor.buffer[1].value != 0) return 4;
    actor.PlayAnimation();
    if (!actor.m_IsPlaying || actor.m_StartTime != 1000) return 5;
    actor.MotionUpdate();
    if (!actor.m_BoneNodeTable.empty() || actor.recursiveCalls != 0) return 1;
    actor.m_BoneMatrix.resize(1);
    actor.m_BoneNodeTable["known"].BoneIndex = 0;
    actor.m_MotionData["known"].push_back({0, 5});
    actor.m_BoneNodeTable["invalid"].BoneIndex = 10;
    actor.m_MotionData["invalid"].push_back({0, 7});
    actor.m_BoneNodeTable["empty"].BoneIndex = 0;
    actor.m_MotionData["empty"] = {};
    actor.MotionUpdate();
    if (actor.m_BoneMatrix[0].value != 5 || actor.buffer[1].value != 5 || actor.m_BoneNodeTable.size() != 3 || actor.recursiveCalls != 0) return 2;
    actor.m_BoneNodeTable["センター"].BoneIndex = 0;
    actor.MotionUpdate();
    return actor.recursiveCalls == 1 && actor.m_BoneMatrix[0].value == 5 ? 0 : 3;
}
'@
$temp = Join-Path $env:TEMP ('senzan-pmd-bones-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config PMD bone matching test passed"
}
