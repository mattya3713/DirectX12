$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\20_Render\PostProcess\PostProcessPipeline.cpp'), [Text.Encoding]::UTF8)
function Get-Statement([string]$pattern) {
    $matchesFound = [regex]::Matches($source, $pattern)
    if ($matchesFound.Count -ne 1) { throw "Expected one statement: $pattern" }
    return $matchesFound[0].Value
}
$count = Get-Statement 'constexpr UINT SRV_COUNT_PER_FRAME\s*=\s*\d+\s*;'
$heap = Get-Statement 'srv_heap_desc\.NumDescriptors\s*=\s*SRV_COUNT_PER_FRAME\s*\*\s*DirectX12::FrameBufferCount\s*;'
$frame = Get-Statement 'const INT frame_srv_offset\s*=\s*static_cast<INT>\(frame_index\s*\*\s*SRV_COUNT_PER_FRAME\)\s*;'
$cpu = Get-Statement 'srv_cpu\.Offset\(frame_srv_offset,\s*srv_size\)\s*;'
$gpu = Get-Statement 'gpu_scene\.Offset\(frame_srv_offset,\s*srv_size\)\s*;'
$backIndex = Get-Statement 'const INT backbuffer_srv_index\s*=\s*\d+\s*;'
$cpuBack = Get-Statement 'srv_backbuffer\.Offset\(backbuffer_srv_index,\s*srv_size\)\s*;'
$gpuBack = Get-Statement 'gpu_backbuffer\.Offset\(backbuffer_srv_index,\s*srv_size\)\s*;'
$offsets = foreach ($name in @('bright', 'blur_a', 'blur_b', 'white')) {
    foreach ($prefix in @('srv', 'gpu')) {
        Get-Statement ("\b${prefix}_${name}\.Offset\(\d+,\s*srv_size\)\s*;")
    }
}
$code = @'
#include <array>
#include <set>
using UINT = unsigned int;
using INT = int;
namespace DirectX12 { constexpr UINT FrameBufferCount = 2; }
__COUNT__
struct Heap { UINT NumDescriptors = 0; };
struct Handle {
    INT value = 0;
    void Offset(INT index, UINT size) { value += index * static_cast<INT>(size); }
};
int main() {
    Heap srv_heap_desc{};
    __HEAP__
    std::set<INT> occupied;
    for (UINT frame_index = 0; frame_index < DirectX12::FrameBufferCount; ++frame_index) {
        const UINT srv_size = 32;
        Handle srv_cpu{};
        Handle gpu_scene{};
        __FRAME__
        __CPU__
        __GPU__
        Handle srv_bright{srv_cpu}, srv_blur_a{srv_cpu}, srv_blur_b{srv_cpu}, srv_white{srv_cpu};
        Handle gpu_bright{gpu_scene}, gpu_blur_a{gpu_scene}, gpu_blur_b{gpu_scene}, gpu_white{gpu_scene};
        __OFFSETS__
        __BACKINDEX__
        Handle srv_backbuffer{srv_cpu};
        Handle gpu_backbuffer{gpu_scene};
        __CPUBACK__
        __GPUBACK__
        const std::array<Handle, 6> cpu{srv_cpu, srv_bright, srv_blur_a, srv_blur_b, srv_white, srv_backbuffer};
        const std::array<Handle, 6> gpu{gpu_scene, gpu_bright, gpu_blur_a, gpu_blur_b, gpu_white, gpu_backbuffer};
        for (size_t i = 0; i < cpu.size(); ++i) {
            if (cpu[i].value != gpu[i].value || cpu[i].value < 0 || cpu[i].value % srv_size != 0) return 1;
            const auto slot = cpu[i].value / srv_size;
            if (slot >= srv_heap_desc.NumDescriptors || !occupied.insert(slot).second) return 2;
        }
    }
    return occupied.size() == 12 ? 0 : 3;
}
'@
$replacements = @{ '__COUNT__'=$count; '__HEAP__'=$heap; '__FRAME__'=$frame; '__CPU__'=$cpu; '__GPU__'=$gpu; '__OFFSETS__'=($offsets -join "`r`n"); '__BACKINDEX__'=$backIndex; '__CPUBACK__'=$cpuBack; '__GPUBACK__'=$gpuBack }
foreach ($key in $replacements.Keys) { $code = $code.Replace($key, $replacements[$key]) }
$temp = Join-Path $env:TEMP ('senzan-postprocess-descriptors-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), $code, [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config PostProcess descriptor test passed"
}
