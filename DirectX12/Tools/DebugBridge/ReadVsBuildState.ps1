param([string[]]$EditableFiles=@(),[string]$EditableFilesBase64='')
$ErrorActionPreference='Stop'
if($EditableFilesBase64){
 $taskDecoded=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($EditableFilesBase64))|ConvertFrom-Json
 $EditableFiles=@()
 foreach($taskFile in $taskDecoded){
  if($taskFile -isnot [string] -or [string]::IsNullOrWhiteSpace($taskFile)){throw 'Invalid editable path.'}
  $EditableFiles+=$taskFile
 }
}
$EditableFiles=@($EditableFiles|ForEach-Object{[IO.Path]::GetFullPath($_)})
$taskRepository=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../..')).TrimEnd('\','/') + [IO.Path]::DirectorySeparatorChar
$taskInstances=@(Get-Process devenv -ErrorAction SilentlyContinue)
if($taskInstances.Count -ne 1){throw 'Cannot uniquely identify Visual Studio.'}
$taskDte=[Runtime.InteropServices.Marshal]::GetActiveObject('VisualStudio.DTE.18.0')
try{
 $taskState=[int]$taskDte.Solution.SolutionBuild.BuildState
 $taskDirty=@()
 foreach($taskDocument in $taskDte.Documents){
  if(!$taskDocument.Saved -and $EditableFiles -contains [string]$taskDocument.FullName){$taskDirty+=[string]$taskDocument.FullName}
 }
 $taskSolution=[IO.Path]::GetFullPath([string]$taskDte.Solution.FullName)
 [pscustomobject]@{VisualStudioPid=$taskInstances[0].Id;BuildState=$taskState;BuildInProgress=($taskState -eq 2);SolutionInThisRepository=$taskSolution.StartsWith($taskRepository,[StringComparison]::OrdinalIgnoreCase);UnsavedEditableFiles=$taskDirty;ReadOnly=$true}|ConvertTo-Json
}finally{[void][Runtime.InteropServices.Marshal]::ReleaseComObject($taskDte)}
