param(
    [ValidateSet('setup', 'build', 'status', 'query', 'explain', 'affected', 'path')]
    [string]$Action = 'status',
    [string]$Text,
    [string]$To,
    [ValidateRange(1, 5)][int]$Depth = 2
)

$ErrorActionPreference = 'Stop'
$repo_root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../..'))
$runtime = Join-Path $repo_root '.ai-project/technical/graphify-runtime'
$python_exe = Join-Path $runtime 'Scripts/python.exe'
$checked_directory = $repo_root
foreach ($part in @('.ai-project', 'technical', 'graphify-runtime')) {
    $checked_directory = Join-Path $checked_directory $part
    if (Test-Path -LiteralPath $checked_directory) {
        $item = Get-Item -LiteralPath $checked_directory -Force
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Runtime path must not contain a link: $checked_directory"
        }
    }
}
if ($Action -eq 'setup') {
    $uv_command = Get-Command uv -ErrorAction Stop
    if (-not (Test-Path -LiteralPath $python_exe)) {
        & $uv_command.Source venv --python 3.12 $runtime
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    & $uv_command.Source pip sync --python $python_exe (Join-Path $PSScriptRoot 'requirements.lock.txt')
    exit $LASTEXITCODE
}
if (-not (Test-Path -LiteralPath $python_exe)) {
    throw 'Run graphify.ps1 -Action setup first. This installs only a project-local environment.'
}
$arguments = @((Join-Path $PSScriptRoot 'graphify_repo.py'), $Action)
if ($Text) { $arguments += $Text }
if ($To) { $arguments += $To }
$arguments += @('--depth', $Depth.ToString())
& $python_exe @arguments
exit $LASTEXITCODE
