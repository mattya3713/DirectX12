$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\00_Scene\Ex_Test\MotionCompare\PlayerAnimationProbeScene.h'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('void Capture()')
$end = $source.IndexOf('void WriteGpuDiagnostics()', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'Probe capture function not found' }
$comPtr = (Join-Path $project 'SourceCode\99_Utility\ComPtr\ComPtr.h').Replace('\', '/')
$prefix = @'
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
using HRESULT = int;
#define E_POINTER -1
#define FAILED(x) ((x) < 0)
#define IID_PPV_ARGS(x) x
#include "COM_PTR_PATH"
constexpr int D3D12_COMMAND_LIST_TYPE_DIRECT = 0, D3D12_RESOURCE_STATE_PRESENT = 1;
struct D3D12_COMMAND_QUEUE_DESC { int Type = 0; };
int liveQueues = 0;
struct ID3D12CommandQueue { int refs = 1; ID3D12CommandQueue() { ++liveQueues; } void AddRef() { ++refs; } void Release() { if (--refs == 0) { --liveQueues; delete this; } } };
bool failQueue = false, failCapture = false, failSave = false;
struct Device { HRESULT CreateCommandQueue(D3D12_COMMAND_QUEUE_DESC*, ID3D12CommandQueue** out) { if (failQueue) return -1; *out = new ID3D12CommandQueue; return 0; } };
struct DirectX12 { Device* device = nullptr; int waits = 0; Device* GetDevice() { return device; } void WaitForGPU() { ++waits; } int GetBackBuffer(int) { return 1; } int GetFrameIndex() { return 0; } };
DirectX12* service = nullptr;
struct ServiceLocator { template<class T> static T* Get() { return service; } };
namespace DirectX {
    constexpr int WIC_FLAGS_NONE = 0, WIC_CODEC_PNG = 0;
    struct ScratchImage { int image = 0; int* GetImages() { return &image; } };
    HRESULT CaptureTexture(ID3D12CommandQueue*, int, bool, ScratchImage&, int, int) { return failCapture ? -1 : 0; }
    int GetWICCodec(int) { return 0; }
    HRESULT SaveToWICFile(int&, int, int, const wchar_t*) { return failSave ? -1 : 0; }
}
struct Probe { std::filesystem::path m_Directory = L"."; unsigned int m_Frame = 0; void Capture(); };
'@.Replace('COM_PTR_PATH', $comPtr)
$test = @'
int main() {
    Probe probe; DirectX12 dx; Device device;
    try { probe.Capture(); return 1; } catch (const std::runtime_error&) {}
    service = &dx;
    try { probe.Capture(); return 2; } catch (const std::runtime_error&) {}
    if (dx.waits != 0) return 3;
    dx.device = &device; failQueue = true;
    try { probe.Capture(); return 4; } catch (const std::runtime_error&) {}
    failQueue = false; failCapture = true;
    try { probe.Capture(); return 5; } catch (const std::runtime_error&) {}
    if (liveQueues != 0) return 6;
    failCapture = false; failSave = true;
    try { probe.Capture(); return 7; } catch (const std::runtime_error&) {}
    if (liveQueues != 0) return 8;
    failSave = false; probe.Capture();
    if (liveQueues != 0) return 9;
    std::ofstream("0000.png") << "existing";
    try { probe.Capture(); return 10; } catch (const std::runtime_error&) {}
    return liveQueues == 0 ? 0 : 11;
}
'@
$temp = Join-Path $env:TEMP ('senzan-probe-capture-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
$body = $source.Substring($begin, $end - $begin).Replace('void Capture()', 'void Probe::Capture()')
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $body + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    $runDir = Join-Path $temp $config
    New-Item -ItemType Directory -Path $runDir | Out-Null
    Push-Location $runDir
    try { & $exe; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE } }
    finally { Pop-Location }
    Write-Output "$config capture guard test passed"
}
