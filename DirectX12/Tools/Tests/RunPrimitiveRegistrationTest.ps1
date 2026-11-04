$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$renderer = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\20_Render\Primitive\PrimitiveMeshRenderer.cpp'), [Text.Encoding]::UTF8)
$level = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\00_Scene\Level\LevelData.h'), [Text.Encoding]::UTF8)
$header = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\20_Render\Primitive\PrimitiveMeshRenderer.h'), [Text.Encoding]::UTF8)
$shape = [regex]::Match($level, 'enum class ePrimitiveShape\s*:\s*int\s*\{[^}]+\};')
$mesh = [regex]::Match($header, 'std::array<Mesh,\s*(\d+)>\s+m_Meshes\s*;')
$limit = [regex]::Match($header, 'static constexpr UINT kMaxInstances\s*=\s*(\d+)\s*;')
$meshIndex = [regex]::Match($renderer, 'int MeshIndex\(ePrimitiveShape Shape\) noexcept \{[^}]+\}')
$begin = $renderer.IndexOf('void PrimitiveMeshRenderer::RegisterPrimitive(')
$end = $renderer.IndexOf('void PrimitiveMeshRenderer::Draw(', $begin)
if (!$shape.Success -or !$mesh.Success -or !$limit.Success -or !$meshIndex.Success -or $begin -lt 0 -or $end -le $begin) { throw 'Primitive registration definitions not found' }
$prefix = @'
#include <array>
#include <vector>
#include <cstddef>
#include <climits>
#undef _ASSERT_EXPR
#define _ASSERT_EXPR(a,b) ((void)0)
#define _T(a) a
namespace DirectX { struct XMMATRIX {}; struct XMFLOAT4 {}; }
'@
$fixture = @"
$($shape.Value)
$($meshIndex.Value)
class PrimitiveMeshRenderer {
public:
    struct Request { ePrimitiveShape Shape; DirectX::XMMATRIX World; DirectX::XMFLOAT4 Color; };
    std::array<int, $($mesh.Groups[1].Value)> m_Meshes{};
    std::vector<Request> m_Pending{};
    static constexpr std::size_t kMaxInstances = $($limit.Groups[1].Value);
    void RegisterPrimitive(ePrimitiveShape Shape, const DirectX::XMMATRIX& World, const DirectX::XMFLOAT4& Color);
};
"@
$suffix = @'
int main() {
    PrimitiveMeshRenderer renderer{};
    DirectX::XMMATRIX matrix{};
    DirectX::XMFLOAT4 color{};
    const int shapeCount = static_cast<int>(ePrimitiveShape::_MAX);
    if (shapeCount != static_cast<int>(renderer.m_Meshes.size())) return 1;
    for (int value = 0; value < shapeCount; ++value) renderer.RegisterPrimitive(static_cast<ePrimitiveShape>(value), matrix, color);
    if (renderer.m_Pending.size() != static_cast<std::size_t>(shapeCount)) return 2;
    for (int value : {-1, shapeCount, INT_MIN, INT_MAX}) renderer.RegisterPrimitive(static_cast<ePrimitiveShape>(value), matrix, color);
    if (renderer.m_Pending.size() != static_cast<std::size_t>(shapeCount)) return 3;
    for (std::size_t i = renderer.m_Pending.size(); i < renderer.kMaxInstances; ++i) renderer.RegisterPrimitive(ePrimitiveShape::Box, matrix, color);
    renderer.RegisterPrimitive(ePrimitiveShape::Box, matrix, color);
    return renderer.m_Pending.size() == renderer.kMaxInstances ? 0 : 4;
}
'@
$temp = Join-Path $env:TEMP ('senzan-primitive-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), $prefix + "`r`n" + $fixture + "`r`n" + $renderer.Substring($begin, $end - $begin) + "`r`n" + $suffix, [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config registration test passed"
}
