$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\20_Render\Debug\DebugColliderRenderer.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf("namespace`n{")
if ($begin -lt 0) { $begin = $source.IndexOf("namespace`r`n{") }
if ($begin -lt 0) { throw 'Geometry namespace not found' }
$end = $source.IndexOf('// 初期化.', $begin)
if ($end -le $begin) { throw 'Geometry namespace end not found' }
$prefix = @'
#include <Windows.h>
#include <tchar.h>
#include <DirectXMath.h>
#include <cmath>
#include <cstring>
#include <algorithm>
'@
$suffix = @'
float DistanceToSegment(const DirectX::XMFLOAT3& p, const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b) {
    float x = b.x-a.x, y = b.y-a.y, z = b.z-a.z, length = x*x+y*y+z*z;
    float t = length > 0 ? std::clamp(((p.x-a.x)*x+(p.y-a.y)*y+(p.z-a.z)*z)/length, 0.0f, 1.0f) : 0.0f;
    float dx = p.x-(a.x+t*x), dy = p.y-(a.y+t*y), dz = p.z-(a.z+t*z);
    return std::sqrt(dx*dx+dy*dy+dz*dz);
}
int main() {
    const DirectX::XMFLOAT3 start{1,2,3}, ends[] = {
        {1,5,3},{4,2,3},{2,5,7},{1,-1,3},{1,2,3},{1.00001f,5,3},{1.00001f,-1,3}
    };
    const DirectX::XMFLOAT3 color{0.2f,0.4f,0.6f};
    const LineVertex sentinel{{123,456,789},{0.7f,0.8f,0.9f}};
    for (const auto& end : ends) {
        LineVertex vertices[CAPSULE_VERTEX_COUNT + 2]{};
        vertices[0] = sentinel;
        vertices[CAPSULE_VERTEX_COUNT + 1] = sentinel;
        BuildCapsuleVertices(vertices + 1, start, end, 0.75f, color);
        if (std::memcmp(&vertices[0], &sentinel, sizeof(sentinel)) != 0 ||
            std::memcmp(&vertices[CAPSULE_VERTEX_COUNT + 1], &sentinel, sizeof(sentinel)) != 0) return 5;
        for (int i = 1; i <= CAPSULE_VERTEX_COUNT; ++i) {
            const LineVertex& vertex = vertices[i];
            if (!std::isfinite(vertex.Position.x) || !std::isfinite(vertex.Position.y) || !std::isfinite(vertex.Position.z)) return 1;
            if (std::fabs(DistanceToSegment(vertex.Position, start, end)-0.75f) > 0.001f) return 2;
            if (std::memcmp(&vertex.Color, &color, sizeof(color)) != 0) return 3;
        }
    }
    LineVertex actual[CAPSULE_VERTEX_COUNT]{}, baseline[CAPSULE_VERTEX_COUNT]{};
    BuildCapsuleVertices(actual, start, ends[0], 0.75f, color);
    BuildVerticalCapsuleVertices(baseline, start, ends[0], 0.75f, color);
    return std::memcmp(actual, baseline, sizeof(actual)) == 0 ? 0 : 4;
}
'@
$temp = Join-Path $env:TEMP ('senzan-capsule-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), $prefix + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $suffix, [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config capsule geometry test passed"
}
