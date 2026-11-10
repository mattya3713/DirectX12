$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$base = Join-Path $project 'SourceCode'
$source = Join-Path $base '99_Utility\Debug\Imgui\UILayoutEditor.cpp'
$model = Join-Path $base '00_Game\10_Object\30_UIObject\UILayoutModel.cpp'
$stack = Join-Path $base '99_Utility\Debug\Imgui\EditorFramework\EditorCommandStack.cpp'
$library = Join-Path $project 'Data\Library'
$temp = Join-Path $env:TEMP ('senzan-ui-mutate-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
$generated = Join-Path $temp 'generated.cpp'
$python = (Get-Command python -All -ErrorAction Stop | Where-Object { $_.Source -notmatch 'WindowsApps' } | Select-Object -First 1).Source
if (!$python) { throw 'A Python installation outside WindowsApps is required' }
& $python (Join-Path $PSScriptRoot 'GenerateUILayoutMutateTest.py') $source $generated
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
foreach ($configuration in @('Debug', 'Release')) {
    $options = if ($configuration -eq 'Debug') { '/Od /MDd /D_DEBUG' } else { '/O2 /MD /DNDEBUG' }
    $exe = Join-Path $temp ($configuration + '.exe')
    $batch = Join-Path $temp ($configuration + '.cmd')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /std:c++20 /EHsc /W3 $options /DUNICODE /D_UNICODE /FI Windows.h /FI d3d12.h /I`"$base`" /I`"$base\99_Utility`" /I`"$base\99_Utility\Debug\Imgui`" /I`"$library`" /Fe`"$exe`" `"$generated`" `"$model`" `"$stack`"`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$configuration mutation test passed"
}
