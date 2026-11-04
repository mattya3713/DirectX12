$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\90_Legacy\PMD\PMDActor.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('PMDActor::PMDActor(')
$end = $source.IndexOf('PMDActor::~PMDActor()', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'PMDActor constructor not found' }
$prefix = @'
#include <stdexcept>
#include <string>
#undef _ASSERT_EXPR
#define _ASSERT_EXPR(condition, message) ((void)(message))
int failure = -1, completed = 0;
void Step(int n) { if (failure == n) throw std::runtime_error("initialization failed"); ++completed; }
namespace DirectX { struct XMMATRIX {}; XMMATRIX XMMatrixIdentity() { return {}; } }
namespace MyString { std::wstring StringToWString(const char*) { return L"failure"; } }
struct DirectX12 {};
struct PMDRenderer { DirectX12 m_pDx12; };
struct ModelData {};
struct PMDParser { void Load(const char*, ModelData&) { Step(0); } };
class PMDActor {
    float _angle = 0;
    PMDRenderer& m_pRenderer;
    DirectX12& m_pDx12;
    int m_pVertexBufferView = 0, m_pIndexBufferView = 0;
    struct Transform { DirectX::XMMATRIX world; } m_Transform;
    DirectX::XMMATRIX* m_MappedMatrices = nullptr;
    ModelData m_ModelData;
    unsigned long m_StartTime = 0;
    bool m_IsPlaying = false;
    void InitializeBoneNodeTable() { Step(1); }
    void CreateVertexIndexBuffers() { Step(2); }
    void CreateTransformView() { Step(3); }
    void CreateMaterialData() { Step(4); }
    void CreateMaterialAndTextureView() { Step(5); }
public:
    PMDActor(const char*, PMDRenderer&);
};
'@
$test = @'
int main() {
    PMDRenderer renderer;
    for (failure = 0; failure < 6; ++failure) {
        completed = 0;
        try { PMDActor actor("test.pmd", renderer); return 1; }
        catch (const std::runtime_error&) { if (completed != failure) return 2; }
    }
    failure = -1; completed = 0;
    PMDActor actor("test.pmd", renderer);
    return completed == 6 ? 0 : 3;
}
'@
$temp = Join-Path $env:TEMP ('senzan-pmd-init-' + [guid]::NewGuid().ToString('N'))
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
    Write-Output "$config PMD initialization failure test passed"
}
