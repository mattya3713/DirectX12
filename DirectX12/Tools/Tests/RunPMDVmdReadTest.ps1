$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\90_Legacy\PMD\PMDActor.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('void PMDActor::LoadVMDFile(')
$end = $source.IndexOf('for (auto& bonemotion : m_MotionData)', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'VMD read section not found' }
$prefix = @'
#include <Windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
namespace DirectX {
    struct XMFLOAT3 { float x, y, z; };
    struct XMFLOAT4 { float x, y, z, w; };
    struct XMFLOAT2 { float x, y; XMFLOAT2(float a, float b) : x(a), y(b) {} };
    XMFLOAT4 XMLoadFloat4(const XMFLOAT4* value) { return *value; }
}
struct VMDKeyFrame { char BoneName[15]{}; unsigned int FrameNo = 0; DirectX::XMFLOAT3 Location{}; DirectX::XMFLOAT4 Quaternion{}; unsigned char Bezier[64]{}; };
struct KeyFrame { unsigned int FrameNo; DirectX::XMFLOAT4 q; DirectX::XMFLOAT2 a, b; KeyFrame(unsigned int f, DirectX::XMFLOAT4 v, DirectX::XMFLOAT2 x, DirectX::XMFLOAT2 y) : FrameNo(f), q(v), a(x), b(y) {} };
class PMDActor { public: std::map<std::string, std::vector<KeyFrame>> m_MotionData; void LoadVMDFile(const char*, const char*); };
'@
$test = @'
void WriteHeader(const char* path, unsigned int count) {
    std::ofstream out(path, std::ios::binary);
    char header[50]{}; out.write(header, sizeof(header));
    out.write(reinterpret_cast<const char*>(&count), sizeof(count));
}
void AppendFrame(const char* path, unsigned int frame) {
    std::ofstream out(path, std::ios::binary | std::ios::app);
    const char name[15] = {'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o'};
    DirectX::XMFLOAT3 location{}; DirectX::XMFLOAT4 quaternion{}; unsigned char bezier[64]{};
    out.write(name, sizeof(name)); out.write(reinterpret_cast<const char*>(&frame), sizeof(frame));
    out.write(reinterpret_cast<const char*>(&location), sizeof(location)); out.write(reinterpret_cast<const char*>(&quaternion), sizeof(quaternion));
    out.write(reinterpret_cast<const char*>(bezier), sizeof(bezier));
}
int main() {
    PMDActor actor;
    WriteHeader("valid.vmd", 2); AppendFrame("valid.vmd", 8); AppendFrame("valid.vmd", 3);
    actor.LoadVMDFile("valid.vmd", "");
    const auto& keys = actor.m_MotionData.at("abcdefghijklmno");
    if (keys.size() != 2 || keys[0].FrameNo != 3 || keys[1].FrameNo != 8) return 1;
    WriteHeader("short.vmd", 2); AppendFrame("short.vmd", 1);
    for (int i = 0; i < 20; ++i) {
        try { actor.LoadVMDFile("short.vmd", ""); return 2; } catch (const std::runtime_error&) {}
        if (keys.size() != 2) return 3;
    }
    WriteHeader("huge.vmd", 0xffffffffu);
    try { actor.LoadVMDFile("huge.vmd", ""); return 4; } catch (const std::runtime_error&) {}
    if (std::remove("valid.vmd") != 0 || std::remove("short.vmd") != 0 || std::remove("huge.vmd") != 0) return 5;
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-pmd-vmd-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n}`r`n" + $test), [Text.UTF8Encoding]::new($true))
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $exe = Join-Path $temp ($config + '.exe')
    $batch = Join-Path $temp ($config + '.cmd')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /W4 /wd4100 $flags /Fe`"$exe`" test.cpp`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    $runDir = Join-Path $temp $config
    New-Item -ItemType Directory -Path $runDir | Out-Null
    Push-Location $runDir
    try { & $exe; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE } }
    finally { Pop-Location }
    Write-Output "$config PMD VMD read test passed"
}
