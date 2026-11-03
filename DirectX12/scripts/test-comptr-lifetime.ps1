$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual C++ tools not found.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$project = Split-Path -Parent $PSScriptRoot
$source = Join-Path $project 'SourceCode'
$test = Join-Path $project 'Tools\Tests\ComPtrLifetimeTest.cpp'
$outputDir = Join-Path $env:TEMP ('senzan-comptr-' + [guid]::NewGuid().ToString('N'))
[void](New-Item -ItemType Directory -Path $outputDir)
$outputExe = Join-Path $outputDir 'ComPtrLifetimeTest.exe'
$command = 'call "{0}" >nul && cl /nologo /std:c++20 /EHsc /MDd /utf-8 /I"{1}" "{2}" /Fe:"{3}" && "{3}"' -f $vcvars, $source, $test, $outputExe
Push-Location $outputDir
try { & cmd.exe /c $command; exit $LASTEXITCODE }
finally { Pop-Location }