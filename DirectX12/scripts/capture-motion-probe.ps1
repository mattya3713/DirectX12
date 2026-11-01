param(
    [Parameter(Mandatory)][string]$Baseline,
    [Parameter(Mandatory)][string]$Candidate,
    [ValidateRange(1, 30000)][int]$Frames = 60,
    [ValidateRange(1, 300)][int]$CaptureStride = 1,
    [ValidateRange(-180, 180)][float]$Yaw = 0,
    [ValidateRange(0, 20)][float]$MoveSpeed = 0,
    [ValidateRange(0.1, 20)][float]$GaitReferenceSpeed = 5,
    [switch]$FootIK,
    [switch]$OneShot,
    [switch]$Sequence,
    [switch]$SamplePoses,
    [switch]$MotionMatching,
    [ValidateRange(1, 3600)][int]$TimeoutSeconds = 120
)

$ErrorActionPreference = 'Stop'
if ($SamplePoses -and -not $Sequence) { throw 'SamplePoses requires Sequence.' }
if ($CaptureStride -gt 1 -and -not $Sequence) { throw 'CaptureStride requires Sequence.' }
$projectPath = Split-Path -Parent $PSScriptRoot
$repositoryPath = Split-Path -Parent $projectPath
$executablePath = Join-Path $projectPath 'x64/Debug/DirectX12.exe'
if (-not (Test-Path -LiteralPath $executablePath)) { throw 'Debug executable is missing.' }
if (Get-Process -Name DirectX12 -ErrorAction SilentlyContinue) {
    throw 'An existing game process is running; leave it untouched.'
}
$capturePath = Join-Path $repositoryPath ('.ai-project/technical/evidence/game_motion_' + (Get-Date -Format 'yyyyMMdd_HHmmss_fff'))
New-Item -ItemType Directory -Path $capturePath | Out-Null
$probeVariables = @{
    SENZAN_MOTION_PROBE = $capturePath
    SENZAN_MOTION_BASELINE = $Baseline
    SENZAN_MOTION_CANDIDATE = $Candidate
    SENZAN_MOTION_FRAMES = [string]$Frames
    SENZAN_MOTION_CAPTURE_STRIDE = [string]$CaptureStride
    SENZAN_MOTION_YAW = $Yaw.ToString([Globalization.CultureInfo]::InvariantCulture)
    SENZAN_MOTION_SPEED = $MoveSpeed.ToString([Globalization.CultureInfo]::InvariantCulture)
    SENZAN_MOTION_GAIT_REFERENCE = $GaitReferenceSpeed.ToString([Globalization.CultureInfo]::InvariantCulture)
    SENZAN_MOTION_FOOT_IK = [string][int]$FootIK.IsPresent
    SENZAN_MOTION_MATCHING = [string][int]$MotionMatching.IsPresent
    SENZAN_MOTION_ONE_SHOT = [string][int]$OneShot.IsPresent
    SENZAN_ANIMATION_SEQUENCE = $(if ($Sequence) { '1' } else { $null })
    SENZAN_SEQUENCE_SAMPLE_POSES = $(if ($SamplePoses) { '1' } else { $null })
}
$previousValues = @{}
$probeProcess = $null
$probeStartTime = $null
$probeWatch = [Diagnostics.Stopwatch]::StartNew()
try {
    try {
        foreach ($name in $probeVariables.Keys) {
            $previousValues[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
            [Environment]::SetEnvironmentVariable($name, $probeVariables[$name], 'Process')
        }
        $probeProcess = Start-Process -FilePath $executablePath -WorkingDirectory $projectPath -WindowStyle Hidden -PassThru `
            -RedirectStandardOutput (Join-Path $capturePath 'stdout.log') -RedirectStandardError (Join-Path $capturePath 'stderr.log')
        $probeHandle = $probeProcess.Handle
        $probeStartTime = $probeProcess.StartTime.ToUniversalTime()
    }
    finally {
        foreach ($name in $previousValues.Keys) {
            [Environment]::SetEnvironmentVariable($name, $previousValues[$name], 'Process')
        }
    }
    Write-Output "Capture: $capturePath"
    Write-Output "Process: $($probeProcess.Id)"
    $remainingMs = [int][Math]::Max(0, ($TimeoutSeconds * 1000 - $probeWatch.Elapsed.TotalMilliseconds))
    if (-not $probeProcess.WaitForExit($remainingMs)) { throw 'Capture deadline reached.' }
    $probeProcess.Refresh()
    Write-Output "Exit code: $($probeProcess.ExitCode)"
    $resultPath = Join-Path $capturePath 'result.txt'
    if (Test-Path -LiteralPath $resultPath) {
        $captureResult = Get-Content -LiteralPath $resultPath -Raw
        Write-Output $captureResult
        if ($captureResult -notmatch '^complete(?:[:\r\n]|$)') { throw 'Motion capture did not complete.' }
    }
    else { throw 'Game exited without a capture result.' }
    if ($probeProcess.ExitCode -ne 0) { throw 'Motion probe failed.' }
}
finally {
    if ($probeProcess) {
        $probeProcess.Refresh()
        if (-not $probeProcess.HasExited) {
            if ($null -ne $probeStartTime -and $probeProcess.StartTime.ToUniversalTime() -eq $probeStartTime) {
                $probeProcess.Kill()
                if (-not $probeProcess.WaitForExit(5000)) { throw 'Owned probe did not exit after termination.' }
            } else {
                throw 'Probe process identity could not be verified; left untouched.'
            }
        }
    }
}
