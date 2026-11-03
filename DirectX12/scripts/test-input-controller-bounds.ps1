$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual C++ tools not found.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$project = Split-Path -Parent $PSScriptRoot
$source = Join-Path $project 'SourceCode'
$library = Join-Path $project 'Data\Library'
$test = Join-Path $project 'Tools\Tests\InputControllerBoundsTest.cpp'
$units = @('Input.cpp', 'KeyInput\KeyInput.cpp', 'Mouse\Mouse.cpp', 'XInput\XInput.cpp')
$files = ($units | ForEach-Object { '"' + (Join-Path $source ('00_Game\50_Input\' + $_)) + '"' }) -join ' '
$outputDir = Join-Path $env:TEMP ('senzan-input-' + [guid]::NewGuid().ToString('N'))
[void](New-Item -ItemType Directory -Path $outputDir)
$outputExe = Join-Path $outputDir 'InputControllerBoundsTest.exe'
$command = 'call "{0}" >nul && cl /nologo /std:c++20 /EHsc /MDd /utf-8 /FIWindows.h /I"{1}" /I"{2}" "{3}" {4} /Fe:"{5}" /link user32.lib && "{5}"' -f $vcvars, $source, $library, $test, $files, $outputExe
Push-Location $outputDir
try { & cmd.exe /c $command; exit $LASTEXITCODE }
finally { Pop-Location }
