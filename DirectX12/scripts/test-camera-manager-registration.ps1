$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual C++ tools not found.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$project = Split-Path -Parent $PSScriptRoot
$source = Join-Path $project 'SourceCode'
$test = Join-Path $project 'Tools\Tests\CameraManagerRegistrationTest.cpp'
$base = Join-Path $source '00_Game\30_Camera\00_Base\CameraBase.cpp'
$manager = Join-Path $source '00_Game\30_Camera\99_Manager\CameraManager.cpp'
$camera = Join-Path $source '00_Game\30_Camera\50_Keyframe\KeyframeCamera.cpp'
$outputDir = Join-Path $env:TEMP ('senzan-camera-manager-' + [guid]::NewGuid().ToString('N'))
[void](New-Item -ItemType Directory -Path $outputDir)
$outputExe = Join-Path $outputDir 'CameraManagerRegistrationTest.exe'
$command = 'call "{0}" >nul && cl /nologo /std:c++20 /EHsc /MDd /DUNICODE /D_UNICODE /I"{1}" /I"{2}" /I"{3}" "{4}" "{5}" "{6}" "{8}" /Fe:"{7}" /link /NODEFAULTLIB:DirectXTex.lib user32.lib && "{7}"' -f $vcvars, $source, (Join-Path $project 'Data\Library'), (Join-Path $project 'Data\Library\DirectXTex\DirectXTex'), $test, $base, $camera, $outputExe, $manager
Push-Location $outputDir
try {
    & cmd.exe /c $command
    exit $LASTEXITCODE
}
finally {
    Pop-Location
}
