$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\20_Resource\Font\FontLoader.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('MyComPtr<ID3D12Resource> CreateAtlasPage(')
$end = $source.IndexOf('std::map<int, FontLoader::FontCache>& Caches()', $begin)
$guardBegin = $source.IndexOf('class FontSelectionGuard final')
$guardEnd = $source.IndexOf('MyComPtr<ID3D12Resource> CreateAtlasPage(', $guardBegin)
$append = [regex]::Match($source, '(?m)^\s*return &p_cache->Glyphs\.try_emplace\(Char, glyph\)\.first->second;')
if ($begin -lt 0 -or $end -le $begin -or $guardBegin -lt 0 -or $guardEnd -le $guardBegin -or !$append.Success) { throw 'Font atlas factory, GDI guard or cache insertion not found' }
$comPtr = (Join-Path $project 'SourceCode\99_Utility\ComPtr\ComPtr.h').Replace('\', '/')
$prefix = @'
#include <stdexcept>
#include <cstddef>
#include <cstdlib>
#include <new>
#include <unordered_map>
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
bool failGlyph = false;
void* operator new(std::size_t size) {
    if (failGlyph) throw std::bad_alloc{};
    if (void* memory = std::malloc(size ? size : 1)) return memory;
    throw std::bad_alloc{};
}
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }
struct GlyphCache { std::unordered_map<wchar_t, int> Glyphs; };
'@.Replace('COM_PTR_PATH', $comPtr)
$appendPrefix = 'const int* AppendGlyph(GlyphCache* p_cache, wchar_t Char, int glyph) {'
$appendSuffix = '}'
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
    if (cleanupOrder != 123) return 5;
    GlyphCache cache{};
    const int* first = AppendGlyph(&cache, L'A', 42);
    if (*first != 42) return 6;
    failGlyph = true;
    try { AppendGlyph(&cache, L'B', 43); return 7; } catch (const std::bad_alloc&) { failGlyph = false; }
    if (cache.Glyphs.size() != 1 || cache.Glyphs.contains(L'B') || &cache.Glyphs.at(L'A') != first) return 8;
    for (wchar_t ch = 1000; ch < 1200; ++ch) AppendGlyph(&cache, ch, ch);
    if (AppendGlyph(&cache, L'A', 99) != first || *first != 42 || cache.Glyphs.size() != 201) return 9;
    return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-font-atlas-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($guardBegin, $guardEnd - $guardBegin) + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $appendPrefix + "`r`n" + $append.Value + "`r`n" + $appendSuffix + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
