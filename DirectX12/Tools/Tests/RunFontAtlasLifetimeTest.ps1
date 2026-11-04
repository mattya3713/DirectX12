$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\20_Resource\Font\FontLoader.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('MyComPtr<ID3D12Resource> CreateAtlasPage(')
$end = $source.IndexOf('std::map<int, FontLoader::FontCache>& Caches()', $begin)
$guardBegin = $source.IndexOf('class FontSelectionGuard final')
$guardEnd = $source.IndexOf('MyComPtr<ID3D12Resource> CreateAtlasPage(', $guardBegin)
if ($begin -lt 0 -or $end -le $begin -or $guardBegin -lt 0 -or $guardEnd -le $guardBegin) { throw 'Font atlas factory or GDI guard not found' }
$comPtr = (Join-Path $project 'SourceCode\99_Utility\ComPtr\ComPtr.h').Replace('\', '/')
$prefix = @'
#include <stdexcept>
#include <cstddef>
using HRESULT = int;
#define E_POINTER -1
#define IID_PPV_ARGS(x) x
#include "COM_PTR_PATH"
using UINT = unsigned int;
using HDC = int;
using HFONT = int;
using HGDIOBJ = int;
int cleanupOrder = 0;
void SelectObject(HDC, HGDIOBJ) { cleanupOrder = cleanupOrder * 10 + 1; }
void DeleteObject(HFONT) { cleanupOrder = cleanupOrder * 10 + 2; }
void DeleteDC(HDC) { cleanupOrder = cleanupOrder * 10 + 3; }
constexpr UINT ATLAS_W = 512, ATLAS_H = 512;
constexpr int DXGI_FORMAT_R8G8B8A8_UNORM=1, D3D12_CPU_PAGE_PROPERTY_WRITE_BACK=2;
constexpr int D3D12_MEMORY_POOL_L0=3, D3D12_HEAP_FLAG_NONE=0, D3D12_RESOURCE_STATE_GENERIC_READ=4;
#define _T(x) x
struct D3D12_RESOURCE_DESC {};
struct CD3DX12_RESOURCE_DESC { static D3D12_RESOURCE_DESC Tex2D(int, UINT, UINT, int, int) { return {}; } };
struct D3D12_HEAP_PROPERTIES {};
struct CD3DX12_HEAP_PROPERTIES : D3D12_HEAP_PROPERTIES { CD3DX12_HEAP_PROPERTIES(int, int) {} };
int live = 0;
bool fail = false;
struct ID3D12Resource {
    int refs = 1;
    ID3D12Resource() { ++live; }
    void AddRef() { ++refs; }
    void Release() { if (--refs == 0) { --live; delete this; } }
};
struct ID3D12Device {
    int CreateCommittedResource(D3D12_HEAP_PROPERTIES*, int, D3D12_RESOURCE_DESC*, int, void*, ID3D12Resource** output) {
        *output = new ID3D12Resource();
        return fail ? -1 : 0;
    }
};
struct DirectX12 { ID3D12Device device; ID3D12Device* GetDevice() { return &device; } };
struct MyAssert {
    template<class Method, class Object, class... Args>
    static void IsFailed(const char*, Method method, Object* object, Args... args) {
        if ((object->*method)(args...) != 0) throw std::runtime_error("create failed");
    }
};
'@.Replace('COM_PTR_PATH', $comPtr)
$test = @'
int main() {
    DirectX12 dx{};
    { auto page = CreateAtlasPage(&dx); if (live != 1 || page->refs != 1) return 1; }
    if (live != 0) return 2;
    fail = true;
    try { auto page = CreateAtlasPage(&dx); return 3; } catch (const std::runtime_error&) {}
    if (live != 0) return 4;
    try { FontSelectionGuard guard{1, 2, 3}; throw std::runtime_error("test"); }
    catch (const std::runtime_error&) {}
    return cleanupOrder == 123 ? 0 : 5;
}
'@
$temp = Join-Path $env:TEMP ('senzan-font-atlas-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($guardBegin, $guardEnd - $guardBegin) + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
    Write-Output "$config font atlas lifetime test passed"
}
