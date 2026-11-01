param(
    [Parameter(Mandatory = $true)]
    [string]$InputFbx,

    [Parameter(Mandatory = $true)]
    [string]$ClipName,

    [string]$BlenderPath,
    [int]$StartFrame = 0,
    [int]$EndFrame = 0,
    [switch]$CloseLoop,
    [switch]$KeepHipMotion,
    [switch]$DryRun,
    [switch]$Force
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$fbxPath = (Resolve-Path -LiteralPath $InputFbx).Path
$skeletonPath = Join-Path $projectRoot 'Data\Model\mmdl\mskin\player.mskn'
$fileName = 'player__' + $ClipName + '.mclp'
$outputPath = Join-Path $projectRoot ('Data\Model\mmdl\mstc\' + $fileName)
$runtimePaths = @(
    (Join-Path $projectRoot ('x64\Debug\Data\Model\mmdl\mstc\' + $fileName)),
    (Join-Path $projectRoot ('x64\Release\Data\Model\mmdl\mstc\' + $fileName))
)

if ($ClipName -cnotmatch '^[A-Za-z][A-Za-z0-9_]*$') {
    throw 'ClipName must start with an ASCII letter and contain only ASCII letters, digits or underscores.'
}
if ($StartFrame -lt 0) {
    throw 'StartFrame must be zero or a positive source frame number.'
}
if ($EndFrame -lt 0 -or ($StartFrame -gt 0 -and $EndFrame -gt 0 -and $EndFrame -lt $StartFrame)) {
    throw 'EndFrame must be zero or a source frame number at or after StartFrame.'
}
if (-not (Test-Path -LiteralPath $skeletonPath -PathType Leaf)) {
    throw "Player skeleton not found: $skeletonPath"
}
if (-not $DryRun -and -not $Force) {
    foreach ($path in @($outputPath) + $runtimePaths) {
        if (Test-Path -LiteralPath $path) {
            throw "Output exists: $path (pass -Force to replace it)"
        }
    }
}

if (-not $BlenderPath) {
    $onPath = Get-Command blender.exe -ErrorAction SilentlyContinue
    if ($onPath) {
        $BlenderPath = $onPath.Source
    } else {
        $installRoot = Join-Path $env:ProgramFiles 'Blender Foundation'
        if (Test-Path -LiteralPath $installRoot) {
            $BlenderPath = Get-ChildItem -LiteralPath $installRoot -Directory |
                Sort-Object Name -Descending |
                ForEach-Object { Join-Path $_.FullName 'blender.exe' } |
                Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } |
                Select-Object -First 1
        }
    }
}
if (-not $BlenderPath -or -not (Test-Path -LiteralPath $BlenderPath -PathType Leaf)) {
    throw 'Blender was not found. Install Blender or pass -BlenderPath.'
}

$converter = Join-Path $PSScriptRoot 'import_mixamo.py'
$blenderArgs = @('-b', '--python-exit-code', '1', '--python', $converter, '--',
    '--fbx', $fbxPath, '--skeleton', $skeletonPath,
    '--output', $outputPath, '--clip-name', $ClipName)
if ($KeepHipMotion) { $blenderArgs += '--keep-hip-motion' }
if ($StartFrame -gt 0) { $blenderArgs += @('--start-frame', [string]$StartFrame) }
if ($EndFrame -gt 0) { $blenderArgs += @('--end-frame', [string]$EndFrame) }
if ($CloseLoop) { $blenderArgs += '--close-loop' }
if ($DryRun) { $blenderArgs += '--dry-run' }
if ($Force) { $blenderArgs += '--force' }
& $BlenderPath @blenderArgs
if ($LASTEXITCODE -ne 0) {
    throw "Mixamo conversion failed with exit code $LASTEXITCODE"
}
if ($DryRun) { exit 0 }

$sourceHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $outputPath).Hash
foreach ($path in $runtimePaths) {
    $directory = Split-Path -Parent $path
    if (-not (Test-Path -LiteralPath $directory -PathType Container)) {
        Write-Host "SKIP runtime copy (directory absent): $directory"
        continue
    }
    Copy-Item -LiteralPath $outputPath -Destination $path -Force
    if ((Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash -ne $sourceHash) {
        throw "Runtime copy hash mismatch: $path"
    }
    Write-Host "COPIED $path"
}
Write-Host "SHA256 $sourceHash"
Write-Host 'Restart the game to reload animation clips.'
