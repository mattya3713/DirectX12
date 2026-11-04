$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\20_Resource\Font\FontLoader.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('int FontLoader::GetDefaultFont()')
$end = $source.IndexOf('FontLoader::FontCache* FontLoader::FindCache(', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'GetDefaultFont not found' }
$prefix = @'
#include <string>
class DirectX12 { public: void* Device{}; void* GetDevice() { return Device; } };
class ServiceLocator { public: static DirectX12* instance; template<class T> static T* Get() { return instance; } };
DirectX12* ServiceLocator::instance = nullptr;
int loadCalls = 0;
class FontLoader {
public:
 static int GetDefaultFont();
 static int LoadFont(const std::wstring& name, int size) { ++loadCalls; return name == L"Meiryo" && size == 32 ? 42 : -1; }
};
'@
$test = @'
int main() {
 if (FontLoader::GetDefaultFont() != -1 || loadCalls != 0) return 1;
 DirectX12 dx;
 ServiceLocator::instance = &dx;
 if (FontLoader::GetDefaultFont() != -1 || loadCalls != 0) return 2;
 dx.Device = &dx;
 if (FontLoader::GetDefaultFont() != 42 || loadCalls != 1) return 3;
 if (FontLoader::GetDefaultFont() != 42 || loadCalls != 1) return 4;
 ServiceLocator::instance = nullptr;
 if (FontLoader::GetDefaultFont() != -1 || loadCalls != 1) return 5;
 ServiceLocator::instance = &dx;
 if (FontLoader::GetDefaultFont() != 42 || loadCalls != 1) return 6;
 return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-default-font-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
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
