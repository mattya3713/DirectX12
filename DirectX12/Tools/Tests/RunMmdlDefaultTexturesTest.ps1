$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\10_Ggraphic\30_Asset\RuntimeModel\MMdl\MmdlRenderer.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('MyComPtr<ID3D12Resource> MmdlRenderer::CreateDefaultTexture(')
$end = $source.IndexOf('void MmdlRenderer::CreateGraphicsPipelineForPMX()', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'Default texture methods not found' }
$shaderBegin = $source.IndexOf('HRESULT MmdlRenderer::CompileShaderFromFile(')
$shaderEnd = $source.IndexOf('HRESULT MmdlRenderer::LoadCompiledShader(', $shaderBegin)
if ($shaderBegin -lt 0 -or $shaderEnd -le $shaderBegin) { throw 'Shader compilation method not found' }
$uploadHeader = Get-Content -Raw (Join-Path $project 'SourceCode\10_Ggraphic\30_Asset\Texture\CpuTextureWrite.h')
$uploadStart = $uploadHeader.IndexOf('inline HRESULT WriteCpuTexture2D(')
if ($uploadStart -lt 0) { throw 'CPU texture write function not found' }
$upload = $uploadHeader.Substring($uploadStart)
$comPtr = (Join-Path $project 'SourceCode\99_Utility\ComPtr\ComPtr.h').Replace('\', '/')
$prefix = @'
#include <array>
#include <vector>
#include <stdexcept>
#include <functional>
#include <cstddef>
#include <string>
using UINT = unsigned int;
using HRESULT = int;
using LPCSTR = const char*;
#define E_POINTER -1
#define _T(x) x
#define IID_PPV_ARGS(x) x
#define FAILED(x) ((x) < 0)
#define RGB(r,g,b) ((r) | ((g) << 8) | ((b) << 16))
#define D3D_COMPILE_STANDARD_FILE_INCLUDE nullptr
#define D3DCOMPILE_DEBUG 1
#define D3DCOMPILE_SKIP_OPTIMIZATION 2
#include "COM_PTR_PATH"
constexpr int DXGI_FORMAT_R8G8B8A8_UNORM=1, D3D12_CPU_PAGE_PROPERTY_WRITE_BACK=2;
constexpr int D3D12_MEMORY_POOL_L0=3, D3D12_HEAP_FLAG_NONE=0, D3D12_RESOURCE_STATE_COMMON=0;
constexpr size_t PMDTexWide = 4;
struct CD3DX12_RESOURCE_DESC { UINT width, height; static CD3DX12_RESOURCE_DESC Tex2D(int, UINT w, UINT h) { return {w, h}; } };
struct CD3DX12_HEAP_PROPERTIES { CD3DX12_HEAP_PROPERTIES(int, int) {} };
struct D3D12_BOX;
struct D3D12_RANGE { std::size_t Begin, End; };
int live = 0;
int activeMaps = 0;
bool failWrite = false;
int liveBlobs = 0;
bool failShader = false;
struct ID3DBlob {
    int refs = 1;
    ID3DBlob() { ++liveBlobs; }
    void AddRef() { ++refs; }
    void Release() { if (--refs == 0) { --liveBlobs; delete this; } }
};
HRESULT D3DCompileFromFile(const wchar_t*, void*, void*, LPCSTR, LPCSTR, int, int, ID3DBlob**, ID3DBlob** errors) {
    *errors = new ID3DBlob();
    return failShader ? -1 : 0;
}
struct ID3D12Resource {
    int refs = 1; UINT width, height; std::vector<unsigned char> pixels;
    ID3D12Resource(UINT w, UINT h) : width(w), height(h) { ++live; }
    void AddRef() { ++refs; }
    void Release() { if (--refs == 0) { --live; delete this; } }
    bool mapped = false;
    HRESULT Map(UINT, const D3D12_RANGE*, void**) {
        mapped = true;
        ++activeMaps;
        return 0;
    }
    void Unmap(UINT, const D3D12_RANGE*) {
        if (!mapped) throw std::logic_error("invalid Unmap");
        mapped = false;
        --activeMaps;
    }
    HRESULT WriteToSubresource(int, const D3D12_BOX*, const void* data, UINT pitch, UINT size) {
        if (failWrite) return -1;
        if (!mapped || pitch != width * 4 || size != pitch * height) return -1;
        const auto* bytes = static_cast<const unsigned char*>(data); pixels.assign(bytes, bytes + pitch * height); return 0;
    }
};
struct ID3D12Device {
    HRESULT CreateCommittedResource(const CD3DX12_HEAP_PROPERTIES*, int, const CD3DX12_RESOURCE_DESC* desc, int state, void*, ID3D12Resource** out) {
        if (state != D3D12_RESOURCE_STATE_COMMON) return -1;
        *out = new ID3D12Resource(desc->width, desc->height); return 0;
    }
};
struct DX { ID3D12Device device; ID3D12Device* GetDevice() { return &device; } };
struct MyAssert {
    static void ErrorBlob(HRESULT result, ID3DBlob* errors) {
        if (!FAILED(result)) return;
        if (errors) errors->Release();
        throw std::runtime_error("shader failed");
    }
    template<class Method, class Object, class... Args>
    static void IsFailed(const char*, Method method, Object* object, Args... args) {
        if (std::invoke(method, object, args...) != 0) throw std::runtime_error("failed");
    }
};
class MmdlRenderer { public: DX m_pDx12; MyComPtr<ID3D12Resource> CreateDefaultTexture(size_t,size_t); MyComPtr<ID3D12Resource> CreateAlphaTexture(); MyComPtr<ID3D12Resource> CreateWhiteTexture(); MyComPtr<ID3D12Resource> CreateBlackTexture(); MyComPtr<ID3D12Resource> CreateGrayGradationTexture(); HRESULT CompileShaderFromFile(const std::wstring&, LPCSTR, LPCSTR, ID3DBlob**); };
'@.Replace('COM_PTR_PATH', $comPtr)
$test = @'
int main() {
    MmdlRenderer renderer;
    {
        auto alpha = renderer.CreateAlphaTexture(); auto white = renderer.CreateWhiteTexture(); auto black = renderer.CreateBlackTexture(); auto gray = renderer.CreateGrayGradationTexture();
        if (live != 4 || alpha->refs != 1 || white->refs != 1 || black->refs != 1 || gray->refs != 1) return 1;
        for (size_t i = 0; i < alpha->pixels.size(); ++i) if (alpha->pixels[i] != (i % 4 == 3 ? 0 : 255)) return 12;
        for (auto byte : white->pixels) if (byte != 255) return 2;
        for (auto byte : black->pixels) if (byte != 0) return 3;
        if (gray->width != 4 || gray->height != 256) return 4;
        for (unsigned int y = 0; y < 256; ++y) for (unsigned int x = 0; x < 4; ++x) {
            const auto offset = (y * 4 + x) * 4;
            if (gray->pixels[offset] != 255 - y || gray->pixels[offset + 1] != 255 - y ||
                gray->pixels[offset + 2] != 255 - y || gray->pixels[offset + 3] != 255) return 5;
        }
    }
    if (live != 0 || activeMaps != 0) return 6;
    failWrite = true;
    try { auto texture = renderer.CreateWhiteTexture(); return 7; } catch (const std::runtime_error&) {}
    if (live != 0 || activeMaps != 0) return 8;
    ID3DBlob* shader = nullptr;
    renderer.CompileShaderFromFile(L"shader", "VS", "vs_5_0", &shader);
    if (liveBlobs != 0) return 9;
    failShader = true;
    try { renderer.CompileShaderFromFile(L"shader", "VS", "vs_5_0", &shader); return 10; } catch (const std::runtime_error&) {}
    return liveBlobs == 0 ? 0 : 11;
}
'@
$temp = Join-Path $env:TEMP ('senzan-mmdl-textures-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $upload + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $source.Substring($shaderBegin, $shaderEnd - $shaderBegin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config Mmdl default textures test passed"
}
