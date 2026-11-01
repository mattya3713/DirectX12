param([string[]]$EditableFiles=@())
$ErrorActionPreference='Stop'
if(Get-Process DirectX12,opencode,cl,link -ErrorAction SilentlyContinue){throw 'Active game/Coder/compiler/linker.'}
$taskNodes=@(Get-CimInstance Win32_Process -Filter "Name='MSBuild.exe'")
if(!$taskNodes.Count){return}
$taskReader=Join-Path $PSScriptRoot 'ReadVsBuildState.ps1'
$taskPathsJson=ConvertTo-Json -InputObject @($EditableFiles) -Compress
$taskPathsBase64=[Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($taskPathsJson))
$taskStateText=& powershell -NoProfile -File $taskReader -EditableFilesBase64 $taskPathsBase64
if($LASTEXITCODE -ne 0){throw 'Cannot verify Visual Studio build state.'}
$taskState=$taskStateText|ConvertFrom-Json
if($taskState.BuildState -ne 3 -or $taskState.BuildInProgress -or !$taskState.SolutionInThisRepository -or @($taskState.UnsavedEditableFiles).Count){throw 'Build incomplete or unsaved target editor changes.'}
foreach($taskNode in $taskNodes){
 if($taskNode.ParentProcessId -ne $taskState.VisualStudioPid -or $taskNode.CommandLine -notmatch '(?i)[-/]nodemode:1(?:\s|$)'){
  throw 'Unverified MSBuild process.'
 }
}
if(Get-Process DirectX12,opencode,cl,link -ErrorAction SilentlyContinue){throw 'Active process appeared during check.'}
Write-Output "Verified $($taskNodes.Count) idle Visual Studio build node(s); BuildState=Done."
