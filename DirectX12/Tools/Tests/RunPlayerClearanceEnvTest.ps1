$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = [IO.File]::ReadAllText((Join-Path $project 'SourceCode\00_Game\10_Object\10_MeshObject\00_Character\00_Player\Player.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('bool ReadClearanceCompare(')
$end = $source.IndexOf("`n`t}", $begin)
if ($begin -lt 0 -or $end -lt 0) { throw 'Clearance reader not found' }
$prefix = @'
#include <initializer_list>
using DWORD = unsigned long;
DWORD test_length{}; char test_value{}; int warnings{};
DWORD GetEnvironmentVariableA(const char*, char* out, DWORD) { out[0] = test_value; return test_length; }
void OutputDebugStringA(const char*) { ++warnings; }
'@
$test = @'
int main() {
 for (bool initial : {false, true}) {
  for (DWORD length : {0ul, 1ul, 2ul, 4ul, 5ul}) {
   for (char value : {'0', '1', 'x', '\0'}) {
    bool expected = initial; int expected_warnings = 0;
    if (length == 1 && value == '1') expected = true;
    else if (length == 1 && value == '0') expected = false;
    else if (length != 0) { expected = false; ++expected_warnings; }
    test_length = length; test_value = value; warnings = 0;
    if (ReadClearanceCompare("test", "warning", initial) != expected || warnings != expected_warnings) return 1;
   }
  }
 }
 return 0;
}
'@
$temp = Join-Path $env:TEMP ('senzan-player-env-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
[IO.File]::WriteAllText((Join-Path $temp 'test.cpp'), ($prefix + "`r`n" + $source.Substring($begin, $end - $begin + 3) + "`r`n" + $test), [Text.UTF8Encoding]::new($true))
$vcvars = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $batch = Join-Path $temp ($config + '.cmd')
    $exe = Join-Path $temp ($config + '.exe')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /std:c++20 /EHsc /W4 $flags /Fe`"$exe`" test.cpp`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config clearance environment test passed"
}
