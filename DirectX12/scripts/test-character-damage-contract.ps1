$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual C++ tools not found.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$project = Split-Path -Parent $PSScriptRoot
$source = Join-Path $project 'SourceCode'
$library = Join-Path $project 'Data\Library'
$test = Join-Path $project 'Tools\Tests\CharacterDamageExceptionTest.cpp'
$outputDir = Join-Path $env:TEMP ('senzan-character-contract-' + [guid]::NewGuid().ToString('N'))
[void](New-Item -ItemType Directory -Path $outputDir)
$command = 'call "{0}" >nul && cl /nologo /std:c++20 /EHsc /MDd /utf-8 /I"{1}" /I"{2}" /c "{3}" /Fo"{4}\test.obj"' -f $vcvars, $source, $library, $test, $outputDir
& cmd.exe /c $command
exit $LASTEXITCODE
