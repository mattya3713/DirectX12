$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual C++ tools not found.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$project = Split-Path -Parent $PSScriptRoot
$source = Join-Path $project 'SourceCode'
$units = @('Tools\Tests\BoxCapsuleContactTest.cpp', 'SourceCode\00_Game\40_Collision\00_Core\ColliderBase.cpp', 'SourceCode\00_Game\40_Collision\00_Capsule\CapsuleCollider.cpp', 'SourceCode\00_Game\40_Collision\00_Box\BoxCollider.cpp', 'SourceCode\00_Game\40_Collision\10_Sphere\SphereCollider.cpp', 'SourceCode\00_Game\40_Collision\00_Core\CollisionMath.cpp')
$files = ($units | ForEach-Object { '"' + (Join-Path $project $_) + '"' }) -join ' '
$outputDir = Join-Path $env:TEMP ('senzan-box-capsule-' + [guid]::NewGuid().ToString('N'))
[void](New-Item -ItemType Directory -Path $outputDir)
$outputExe = Join-Path $outputDir 'BoxCapsuleContactTest.exe'
$command = 'call "{0}" >nul && cl /nologo /std:c++20 /EHsc /MDd /utf-8 /DNOMINMAX /FIWindows.h /I"{1}" {2} /Fe:"{3}" && "{3}"' -f $vcvars, $source, $files, $outputExe
Push-Location $outputDir
try { & cmd.exe /c $command; exit $LASTEXITCODE }
finally { Pop-Location }