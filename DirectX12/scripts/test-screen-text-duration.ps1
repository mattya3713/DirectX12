$ErrorActionPreference = 'Stop'

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual C++ tools not found.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$project = Split-Path -Parent $PSScriptRoot
$source = Join-Path $project 'SourceCode'
$test = Join-Path $project 'Tools\Tests\ScreenTextDurationTest.cpp'
$implementation = Join-Path $source '00_Game\20_UI\ScreenText.cpp'
$comptr = Join-Path $source '99_Utility\ComPtr\ComPtr.h'
$outputDir = Join-Path $env:TEMP ('senzan-screen-text-' + [guid]::NewGuid().ToString('N'))
[void](New-Item -ItemType Directory -Path $outputDir)
$outputExe = Join-Path $outputDir 'ScreenTextDurationTest.exe'
$command = 'call "{0}" >nul && cl /nologo /std:c++20 /EHsc /Gy /MDd /I"{1}" /I"{2}" /FI d3d12.h /FI"{3}" "{4}" "{5}" /Fe:"{6}" /link /OPT:REF && "{6}"' -f $vcvars, $source, (Join-Path $project 'Data\Library'), $comptr, $test, $implementation, $outputExe
Push-Location $outputDir
try {
    & cmd.exe /c $command
    exit $LASTEXITCODE
}
finally {
    Pop-Location
}
