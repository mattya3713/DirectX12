$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\20_Resource\Font\FontLoader.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('int FontLoader::GetDefaultFont()')
$end = $source.IndexOf('FontLoader::FontCache* FontLoader::FindCache(', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'GetDefaultFont not found' }
$registryPath = (Join-Path $project 'SourceCode\20_Resource\Font\FontRegistry.h').Replace('\', '/')
$registrySource = Get-Content -Raw (Join-Path $project 'SourceCode\20_Resource\Font\FontRegistry.cpp')
$registryBegin = $registrySource.IndexOf('void FontRegistry::ResetResolvedFonts()')
$registryEnd = $registrySource.IndexOf('#ifndef FONT_REGISTRY_NO_DEFAULT_LOADER', $registryBegin)
if ($registryBegin -lt 0 -or $registryEnd -le $registryBegin) { throw 'Font registry reset not found' }
$reset = $registrySource.Substring($registryBegin, $registryEnd - $registryBegin)
$prefix = @'
#include <map>
#include <string>
#include "REGISTRY_PATH"
class DirectX12 { public: void* Device{}; void* GetDevice() { return Device; } };
class ServiceLocator { public: static DirectX12* instance; template<class T> static T* Get() { return instance; } };
DirectX12* ServiceLocator::instance = nullptr;
int g_DefaultFontId = -1;
int loadCalls = 0;
bool failLoad = false;
std::map<int, int>& Caches() {
    static std::map<int, int> caches;
    return caches;
}
std::vector<FontRegistry::Entry>& Table() {
    static std::vector<FontRegistry::Entry> entries;
    return entries;
}
class FontLoader {
public:
    static int GetDefaultFont();
    static void Clear();
    static int LoadFont(const std::wstring& name, int size) {
        ++loadCalls;
        if (failLoad || name != L"Meiryo" || size != 32) return -1;
        Caches()[40 + loadCalls] = size;
        return 40 + loadCalls;
    }
};
'@.Replace('REGISTRY_PATH', $registryPath)
$test = @'
int main() {
 if (FontLoader::GetDefaultFont() != -1 || loadCalls != 0) return 1;
 DirectX12 dx;
 ServiceLocator::instance = &dx;
 if (FontLoader::GetDefaultFont() != -1 || loadCalls != 0) return 2;
 dx.Device = &dx;
 failLoad = true;
 if (FontLoader::GetDefaultFont() != -1 || loadCalls != 1 || !Caches().empty()) return 3;
 failLoad = false;
 if (FontLoader::GetDefaultFont() != 42 || loadCalls != 2 || Caches().count(42) != 1) return 4;
 if (FontLoader::GetDefaultFont() != 42 || loadCalls != 2) return 5;
 ServiceLocator::instance = nullptr;
 if (FontLoader::GetDefaultFont() != -1 || loadCalls != 2) return 6;

 Table().push_back({"ui", "font.ttf", L"Meiryo", 32, 42, true});
 FontRegistry::ResetResolvedFonts();
 FontLoader::Clear();
 FontLoader::Clear();
 if (!Caches().empty() || Table().size() != 1) return 7;
 const auto& entry = Table().front();
 if (entry.Id != "ui" || entry.File != "font.ttf" || entry.Family != L"Meiryo" ||
     entry.LoaderFontId != -1 || entry.Fallback) return 8;
 ServiceLocator::instance = &dx;
 if (FontLoader::GetDefaultFont() != 43 || loadCalls != 3 || Caches().count(43) != 1) return 9;
 return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-default-font-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $reset + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
$vcvars = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $batch = Join-Path $temp ($config + '.cmd')
    $exe = Join-Path $temp ($config + '.exe')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /W4 /WX $flags /Fe`"$exe`" test.cpp`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config default font availability passed"
}
