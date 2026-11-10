$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$source = Join-Path $project 'SourceCode'
$library = Join-Path $project 'Data\Library'
$test = Join-Path $PSScriptRoot 'RuntimeConverterPmxBoneNameTest.cpp'
$units = @(
    '10_Ggraphic\30_Asset\RuntimeFormat\RuntimeFormatIO.cpp',
    '10_Ggraphic\30_Asset\Parser\PMXParser.cpp',
    '10_Ggraphic\30_Asset\Parser\XParser.cpp',
    '10_Ggraphic\90_Legacy\PMX\VMD\VMDLoader.cpp',
    '99_Utility\String\String.cpp'
)
$files = ($units | ForEach-Object { '"' + (Join-Path $source $_) + '"' }) -join ' '
$includes = @($source, (Join-Path $source '10_Ggraphic'), (Join-Path $source '99_Utility'),
    $library, (Join-Path $library 'DirectXTex\Common'), (Join-Path $library 'DirectXTex\DirectXTex'))
$includeFlags = ($includes | ForEach-Object { '/I"' + $_ + '"' }) -join ' '
$temp = Join-Path $env:TEMP ('senzan-pmx-bone-name-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($config in @('Debug', 'Release')) {
    $flags = if ($config -eq 'Debug') { '/MDd /Od /D_DEBUG' } else { '/MD /O2 /DNDEBUG' }
    $exe = Join-Path $temp ($config + '.exe')
    $batch = Join-Path $temp ($config + '.cmd')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /utf-8 /std:c++20 /EHsc /DUNICODE /D_UNICODE /Gy /FIstdafx.h $flags $includeFlags `"$test`" $files /Fe`"$exe`" /link /OPT:REF /NODEFAULTLIB:DirectXTex.lib`r`n@if errorlevel 1 exit /b %errorlevel%`r`n@`"$exe`"`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$config PMX bone name test passed"
}
