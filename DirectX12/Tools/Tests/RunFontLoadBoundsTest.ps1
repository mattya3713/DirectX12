$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\20_Resource\Font\FontLoader.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('int FontLoader::LoadFont(')
$end = $source.IndexOf('// 既定フォント', $begin)
if ($begin -lt 0 -or $end -le $begin) { throw 'FontLoader::LoadFont not found' }
$prefix = @'
#include <limits>
#include <string>
int calls = 0;
int result = 0;
class FontLoader {
public:
 static int LoadFont(const std::wstring&, int);
 static int CreateCache(const std::wstring&, int) { ++calls; return result; }
};
'@
$test = @'
int main() {
 if (FontLoader::LoadFont(L"test", (std::numeric_limits<int>::min)()) != -1 || calls != 0) return 1;
 result = 12;
 if (FontLoader::LoadFont(L"test", 32) != 12 || calls != 1) return 2;
 calls = 0; result = -1;
 if (FontLoader::LoadFont(L"test", 32) != -1 || calls != 2) return 3;
 calls = 0; result = 12;
 if (FontLoader::LoadFont(L"test", -1) != 12 || calls != 1) return 4;
 return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-font-bounds-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin, $end - $begin) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
$vcvars = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $batch = Join-Path $temp ($config + '.cmd')
    $exe = Join-Path $temp ($config + '.exe')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /W4 $flags /Fe`"$exe`" test.cpp`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config font bounds test passed"
}
