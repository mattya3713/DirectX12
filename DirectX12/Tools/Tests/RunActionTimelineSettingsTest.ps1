$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$source = Join-Path $PSScriptRoot 'ActionTimelineSettingsTest.cpp'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }

$output = Join-Path $env:TEMP ('senzan-action-tracks-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $output | Out-Null
Push-Location $output
try {
    foreach ($configuration in 'Debug', 'Release') {
        $flags = if ($configuration -eq 'Debug') { '/Od /MDd /D_DEBUG' } else { '/O2 /MD /DNDEBUG' }
        $exe = Join-Path $output "$configuration.exe"
        $command = "`"$vcvars`" >nul && cl /nologo /std:c++20 /EHsc /W4 /WX $flags /I`"$project\SourceCode`" /I`"$project\Data\Library`" /Fe`"$exe`" `"$source`""
        & cmd.exe /c $command
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        & $exe
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        Write-Output "$configuration action timeline settings test passed"
    }
}
finally { Pop-Location }
