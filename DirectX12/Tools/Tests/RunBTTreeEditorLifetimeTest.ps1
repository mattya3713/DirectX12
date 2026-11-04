$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$base = Join-Path $project 'SourceCode'
$lib = Join-Path $project 'Data\Library'
$source = [IO.File]::ReadAllText((Join-Path $base '99_Utility\Debug\Imgui\BTTreeEditor.cpp'), [Text.Encoding]::UTF8)
$begin = $source.IndexOf('BTTreeEditor::BTTreeEditor()')
$ctorEnd = $source.IndexOf('// 編集画面を描画する.', $begin)
$build = $source.IndexOf('std::unique_ptr<RootNode> BTTreeEditor::BuildRuntime(')
$buildEnd = $source.IndexOf('// 編集データを一括差し替える.', $build)
$apply = $source.IndexOf('void BTTreeEditor::ApplyModel(', $buildEnd)
$applyEnd = $source.IndexOf('// ツリー階層を描画する.', $apply)
if ($begin -lt 0 -or $ctorEnd -lt 0 -or $build -lt 0 -or $buildEnd -lt 0 -or $apply -lt 0 -or $applyEnd -lt 0) { throw 'BTTreeEditor method markers not found' }
$temp = Join-Path $env:TEMP ('senzan-bt-lifetime-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
$prefix = @"
#include <algorithm>
#include "99_Utility/Debug/Imgui/BTTreeEditor.h"
#include "99_Utility/BehaviorTree/ActionNode.h"
#include "99_Utility/BehaviorTree/CompositeNodeBase.h"
#include "99_Utility/BehaviorTree/DecoratorNode.h"
#include "99_Utility/BehaviorTree/SelectorNode.h"
#include "99_Utility/BehaviorTree/SequenceNode.h"
"@
$extracted = Join-Path $temp 'extracted.cpp'
[IO.File]::WriteAllText($extracted, $prefix + "`r`n" + $source.Substring($begin, $ctorEnd - $begin) + "`r`n" + $source.Substring($build, $buildEnd - $build) + "`r`n" + $source.Substring($apply, $applyEnd - $apply), [Text.UTF8Encoding]::new($true))
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (!$vcvars) { throw 'Visual C++ tools not found' }
$test = Join-Path $PSScriptRoot 'BTTreeEditorLifetimeTest.cpp'
$model = Join-Path $base '99_Utility\BehaviorTree\BTEditorModel.cpp'
foreach ($configuration in @('Debug', 'Release')) {
    $runtime = if ($configuration -eq 'Debug') { 'MDd' } else { 'MD' }
    $define = if ($configuration -eq 'Debug') { '/D_DEBUG' } else { '/DNDEBUG' }
    $exe = Join-Path $temp ($configuration + '.exe')
    $batch = Join-Path $temp ($configuration + '.cmd')
    $command = "@call `"$vcvars`" >nul`r`n@cd /d `"$temp`"`r`n@cl /nologo /std:c++20 /EHsc /W3 /Gy /$runtime $define /DUNICODE /D_UNICODE /I`"$base`" /I`"$base\99_Utility`" /I`"$base\99_Utility\Debug\Imgui`" /I`"$lib`" /Fe`"$exe`" `"$test`" `"$extracted`" `"$model`" /link /OPT:REF`r`n@exit /b %errorlevel%`r`n"
    [IO.File]::WriteAllText($batch, $command, [Text.Encoding]::ASCII)
    & cmd.exe /c $batch
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "$configuration lifetime test passed"
}