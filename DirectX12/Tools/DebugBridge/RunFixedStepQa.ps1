param(
    [Parameter(Mandatory=$true)][string]$SequencePath,
    [Parameter(Mandatory=$true)][string]$OutputRoot,
    [ValidateRange(5,3600)][int]$TimeoutSeconds = 120,
    [ValidateRange(0,30)][double]$WaitAfterFirstStepSeconds = 0,
    [ValidateSet('default','clean','side','reverse-close','feet-oblique')][string]$ViewMode = 'default',
    [switch]$Capture,
    [ValidateRange(1, [int]::MaxValue)][int]$CaptureEveryNSteps = 1,
    [string]$ImportantRangesJson = '',
    [switch]$CollisionReview,
    [switch]$ValidateOnly
)
$ErrorActionPreference = 'Stop'
if ($CollisionReview -and -not $Capture) { throw 'CollisionReview requires Capture.' }
if (-not (Get-Command Get-FileHash -ErrorAction SilentlyContinue)) {
    Import-Module (Join-Path $PSHOME 'Modules\Microsoft.PowerShell.Utility\Microsoft.PowerShell.Utility.psd1') -Force
}

function Test-JsonNumber([object]$Value) {
    return ($Value -is [int] -or $Value -is [long] -or $Value -is [double] -or $Value -is [decimal] -or $Value -is [single])
}

function Test-ShouldCaptureStep([int]$StepIndex) {
    if (-not $Capture) { return $false }
    if (($StepIndex % $CaptureEveryNSteps) -eq 0) { return $true }
    foreach ($taskRange in $taskImportantRanges) {
        if ($StepIndex -ge $taskRange.begin -and $StepIndex -le $taskRange.end) { return $true }
    }
    return $false
}

$taskSequenceFile = (Resolve-Path -LiteralPath $SequencePath).Path
$taskOutputRoot = (Resolve-Path -LiteralPath $OutputRoot).Path
if (-not (Test-Path -LiteralPath $taskOutputRoot -PathType Container)) { throw 'OutputRoot must be an existing directory.' }
$taskSequence = Get-Content -LiteralPath $taskSequenceFile -Raw | ConvertFrom-Json
if (-not (Test-JsonNumber $taskSequence.hz) -or [double]$taskSequence.hz -ne [int]$taskSequence.hz -or [int]$taskSequence.hz -lt 1 -or [int]$taskSequence.hz -gt 240) { throw 'hz must be an integer from 1 to 240.' }
$taskSteps = @($taskSequence.steps)
$taskSetup = $null
if ($taskSequence.PSObject.Properties.Name -contains 'initial_conditions') {
    $taskSetup = $taskSequence.initial_conditions
    if ($null -eq $taskSetup -or $taskSetup -isnot [pscustomobject] -or @($taskSetup.PSObject.Properties).Count -eq 0) { throw 'initial_conditions must be a nonempty object.' }
    foreach ($taskProperty in $taskSetup.PSObject.Properties) {
        if ($taskProperty.Name -notin @('player_position','boss_position','player_yaw','boss_yaw','charge_ult_ratio','boss_state')) { throw 'Unknown initial condition.' }
        if ($taskProperty.Name -eq 'boss_state' -and (($taskProperty.Value -isnot [int] -and $taskProperty.Value -isnot [long]) -or $taskProperty.Value -notin @(3,4,5,6,7,10,11,12,13))) { throw 'Initial Boss state must be a supported combat action.' }
        $taskNumbers = @($taskProperty.Value)
        $taskExpectedCount = if ($taskProperty.Name -like '*_position') { 3 } else { 1 }
        if ($taskExpectedCount -eq 3 -and $taskProperty.Value -isnot [System.Array]) { throw 'Initial position must be an array.' }
        if ($taskExpectedCount -eq 1 -and -not (Test-JsonNumber $taskProperty.Value)) { throw 'Initial scalar must be a number.' }
        if ($taskNumbers.Count -ne $taskExpectedCount) { throw 'Invalid initial condition shape.' }
        foreach ($taskNumber in $taskNumbers) {
            if (-not (Test-JsonNumber $taskNumber) -or [double]::IsNaN([double]$taskNumber) -or [double]::IsInfinity([double]$taskNumber) -or [Math]::Abs([double]$taskNumber) -gt 10000) { throw 'Invalid initial condition number.' }
        }
        if ($taskProperty.Name -eq 'charge_ult_ratio' -and ([double]$taskProperty.Value -lt 0 -or [double]$taskProperty.Value -gt 1)) { throw 'Charge ratio must be in 0..1.' }
    }
}
if ($taskSteps.Count -lt 1 -or $taskSteps.Count -gt 10000) { throw 'steps must contain 1 to 10000 entries.' }
foreach ($taskStep in $taskSteps) {
    if ($null -eq $taskStep -or $null -eq $taskStep.held -or $null -eq $taskStep.extraHeld -or $null -eq $taskStep.move) { throw 'Each step needs held, extraHeld and move.' }
    foreach ($taskButton in @($taskStep.held, $taskStep.extraHeld)) {
        if (-not (Test-JsonNumber $taskButton) -or [double]$taskButton -ne [int]$taskButton -or [int]$taskButton -lt 0 -or [int]$taskButton -gt 10) { throw 'Button must be an integer from 0 to 10.' }
    }
    $taskMove = @($taskStep.move)
    if ($taskMove.Count -ne 2) { throw 'move needs two numbers.' }
    if (-not (Test-JsonNumber $taskMove[0]) -or -not (Test-JsonNumber $taskMove[1])) { throw 'move needs two numbers.' }
    $taskX = [double]$taskMove[0]
    $taskY = [double]$taskMove[1]
    if ([double]::IsNaN($taskX) -or [double]::IsInfinity($taskX) -or [double]::IsNaN($taskY) -or [double]::IsInfinity($taskY) -or ($taskX * $taskX + $taskY * $taskY) -gt 1.00001) { throw 'move must be finite and have length at most 1.' }
}
$taskImportantRanges = @()
if ((-not $Capture) -and ($CaptureEveryNSteps -ne 1 -or -not [string]::IsNullOrWhiteSpace($ImportantRangesJson))) { throw 'CaptureEveryNSteps and ImportantRangesJson require Capture.' }
if ($CollisionReview -and ($CaptureEveryNSteps -ne 1 -or -not [string]::IsNullOrWhiteSpace($ImportantRangesJson))) { throw 'CollisionReview does not support non-default capture sampling.' }
if (-not [string]::IsNullOrWhiteSpace($ImportantRangesJson)) {
    $taskParsedRanges = $null
    # Windows PowerShell 5.1 can unwrap a top-level single-item array.
    try { $taskParsedRanges = (ConvertFrom-Json -InputObject ('{"ranges":' + $ImportantRangesJson + '}')).ranges } catch { throw 'ImportantRangesJson is not valid JSON.' }
    if ($null -eq $taskParsedRanges -or $taskParsedRanges -isnot [System.Array]) { throw 'ImportantRangesJson must be a JSON array of ranges.' }
    foreach ($taskRange in @($taskParsedRanges)) {
        if ($null -eq $taskRange -or $taskRange -isnot [pscustomobject]) { throw 'Each important range must be an object with begin and end.' }
        $taskRangeNames = @($taskRange.PSObject.Properties.Name)
        if ($taskRangeNames.Count -ne 2 -or 'begin' -notin $taskRangeNames -or 'end' -notin $taskRangeNames) { throw 'Each important range must have exactly begin and end.' }
        $taskBegin = $taskRange.begin
        $taskEnd = $taskRange.end
        if (-not (Test-JsonNumber $taskBegin) -or -not (Test-JsonNumber $taskEnd) -or [double]$taskBegin -ne [int]$taskBegin -or [double]$taskEnd -ne [int]$taskEnd) { throw 'Important range bounds must be integers.' }
        if ([int]$taskBegin -lt 0 -or [int]$taskBegin -gt [int]$taskEnd -or [int]$taskEnd -ge $taskSteps.Count) { throw 'Important range must satisfy 0 <= begin <= end < the step count.' }
        $taskImportantRanges += ,[pscustomobject]@{begin=[int]$taskBegin;end=[int]$taskEnd}
    }
}
$taskSamplingRequested = ($CaptureEveryNSteps -ne 1) -or ($taskImportantRanges.Count -gt 0)
$taskExpectedCaptureCount = 0
for ($taskIndex = 0; $taskIndex -lt $taskSteps.Count; ++$taskIndex) { if (Test-ShouldCaptureStep $taskIndex) { $taskExpectedCaptureCount++ } }
$taskSequenceHash = (Get-FileHash -LiteralPath $taskSequenceFile -Algorithm SHA256).Hash
if ($ValidateOnly) {
    [pscustomobject]@{valid=$true;steps=$taskSteps.Count;hz=[int]$taskSequence.hz;capture=$Capture.IsPresent;captureEveryNSteps=$CaptureEveryNSteps;captureImportantRanges=$taskImportantRanges;captureExpectedCount=$taskExpectedCaptureCount;collisionReview=$CollisionReview.IsPresent;viewMode=$ViewMode;sequenceSha256=$taskSequenceHash;gameLaunched=$false} | ConvertTo-Json -Compress
    exit 0
}

$taskProjectDir = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$taskGuard = Join-Path $PSScriptRoot 'AssertNoActiveBuild.ps1'
if (-not (Test-Path -LiteralPath $taskGuard -PathType Leaf)) { throw 'Process guard is missing.' }
& $taskGuard | Out-Null
$taskExecutable = Join-Path $taskProjectDir 'x64/Debug/DirectX12.exe'
if (-not (Test-Path -LiteralPath $taskExecutable -PathType Leaf)) { throw 'Debug executable is missing.' }
$taskExeHash = (Get-FileHash -LiteralPath $taskExecutable -Algorithm SHA256).Hash
$taskRunId = [Guid]::NewGuid().ToString('N')
$taskRunDir = Join-Path $taskOutputRoot "fixed_step_qa_$taskRunId"
if (Test-Path -LiteralPath $taskRunDir) { throw 'Run directory already exists.' }
New-Item -ItemType Directory -Path $taskRunDir -ErrorAction Stop | Out-Null
$taskGameDir = Join-Path $taskRunDir 'game'
New-Item -ItemType Directory -Path $taskGameDir -ErrorAction Stop | Out-Null
Copy-Item -LiteralPath $taskSequenceFile -Destination (Join-Path $taskRunDir 'sequence.json')
if ((Get-FileHash -LiteralPath (Join-Path $taskRunDir 'sequence.json')).Hash -ne $taskSequenceHash) { throw 'Sequence copy mismatch.' }
$taskLogPath = Join-Path $taskRunDir 'protocol.jsonl'
$taskUtf8 = New-Object System.Text.UTF8Encoding($false)
$taskWatch = [Diagnostics.Stopwatch]::StartNew()
$taskStarted = [DateTimeOffset]::UtcNow
$taskProc = $null
$taskPipe = $null
$taskReader = $null
$taskWriter = $null
$taskProcessStart = $null
$taskVerifiedOwner = $false
$taskCompletedSteps = 0
$taskRequests = 0
$taskOutcome = 'failed'
$taskError = ''
$taskNaturalExit = $false
$taskExitCode = $null
$taskInitial = $null
$taskWaitObserved = $null
$taskWaitMatched = $null
$taskQuitAcknowledged = $false

function Get-RemainingMs {
    $remaining = [int][Math]::Floor(($TimeoutSeconds - $taskWatch.Elapsed.TotalSeconds) * 1000)
    if ($remaining -le 0) { throw 'Overall wall-clock deadline reached.' }
    return $remaining
}

function Write-ProtocolLine([object]$Item) {
    $line = $Item | ConvertTo-Json -Compress -Depth 16
    [IO.File]::AppendAllText($taskLogPath, $line + "`n", $taskUtf8)
}

function Send-Request([string]$Command, [hashtable]$Payload, [string]$Id) {
    $message = [ordered]@{protocolVersion=1;type='request';id=$Id;command=$Command;payload=$Payload}
    Write-ProtocolLine @{direction='request';wallSeconds=$taskWatch.Elapsed.TotalSeconds;message=$message}
    $taskWriter.WriteLine(($message | ConvertTo-Json -Compress -Depth 16))
    $script:taskRequests++
    $pending = $taskReader.ReadLineAsync()
    if (-not $pending.Wait((Get-RemainingMs))) { throw "Response deadline reached for $Command; do not retry." }
    $line = $pending.Result
    if ([string]::IsNullOrWhiteSpace($line)) { throw "Pipe closed before response to $Command." }
    $reply = $line | ConvertFrom-Json
    Write-ProtocolLine @{direction='response';wallSeconds=$taskWatch.Elapsed.TotalSeconds;message=$reply}
    if ($reply.id -ne $Id -or $reply.type -ne 'response' -or -not $reply.ok) { throw "Invalid or failed response to $Command." }
    return $reply.payload
}

try {
    $taskOldEnv = @{}
    $taskKeys = @([Environment]::GetEnvironmentVariables('Process').Keys | Where-Object { $_ -like 'SENZAN_*' })
    $taskKeys += @('SENZAN_GAMEPLAY_REPLAY','SENZAN_GAMEPLAY_REPLAY_CAPTURE','SENZAN_QA_FIXED_STEP_HZ','SENZAN_QA_RUN_ID','SENZAN_QA_VIEW_MODE','SENZAN_PLAYER_PROBE_NOACTIVATE')
    foreach ($taskKey in ($taskKeys | Select-Object -Unique)) {
        $taskOldEnv[$taskKey] = [Environment]::GetEnvironmentVariable($taskKey, 'Process')
        [Environment]::SetEnvironmentVariable($taskKey, $null, 'Process')
    }
    try {
        $env:SENZAN_GAMEPLAY_REPLAY = $taskGameDir
        $env:SENZAN_GAMEPLAY_REPLAY_CAPTURE = if ($Capture) { '1' } else { '0' }
        $env:SENZAN_QA_FIXED_STEP_HZ = [string][int]$taskSequence.hz
        $env:SENZAN_QA_RUN_ID = $taskRunId
        if ($ViewMode -eq 'clean') { $env:SENZAN_QA_VIEW_MODE = '1' }
        elseif ($ViewMode -eq 'side') { $env:SENZAN_QA_VIEW_MODE = '2' }
        elseif ($ViewMode -eq 'reverse-close') { $env:SENZAN_QA_VIEW_MODE = '3' }
        elseif ($ViewMode -eq 'feet-oblique') { $env:SENZAN_QA_VIEW_MODE = '4' }
        $env:SENZAN_PLAYER_PROBE_NOACTIVATE = '1'
        $taskProc = Start-Process -FilePath $taskExecutable -WorkingDirectory (Split-Path -Parent $taskExecutable) -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $taskRunDir 'stdout.log') -RedirectStandardError (Join-Path $taskRunDir 'stderr.log')
        $taskProcessHandle = $taskProc.Handle
        $taskProcessStart = $taskProc.StartTime.ToUniversalTime()
    }
    finally {
        foreach ($taskKey in $taskOldEnv.Keys) { [Environment]::SetEnvironmentVariable($taskKey, $taskOldEnv[$taskKey], 'Process') }
    }
    $taskPipe = New-Object System.IO.Pipes.NamedPipeClientStream('.', 'senzan.debugbridge.control.v1', [System.IO.Pipes.PipeDirection]::InOut, [System.IO.Pipes.PipeOptions]::Asynchronous)
    $taskPipe.Connect((Get-RemainingMs))
    $taskReader = New-Object System.IO.StreamReader($taskPipe, $taskUtf8)
    $taskWriter = New-Object System.IO.StreamWriter($taskPipe, $taskUtf8)
    $taskWriter.AutoFlush = $true
    $taskHandshake = Send-Request 'handshake' @{} "$taskRunId-handshake"
    if ($taskHandshake.server -ne 'SenzanGame') { throw 'Unexpected DebugBridge server.' }
    $taskPoll = 0
    do {
        $taskStatus = Send-Request 'qa.fixed_status' @{} "$taskRunId-status-$taskPoll"
        $taskPoll++
        if (-not $taskStatus.available -or $taskStatus.runId -ne $taskRunId -or [int]$taskStatus.processId -ne $taskProc.Id) { throw 'Pipe is not owned by the launched QA process.' }
        $taskVerifiedOwner = $true
        if ($taskStatus.error) { throw "Replay startup failed: $($taskStatus.error)" }
        if (-not $taskStatus.ready) { Start-Sleep -Milliseconds 100 }
    } while (-not $taskStatus.ready)
    if ([int]$taskStatus.nextStep -ne 0 -or [int]$taskStatus.hz -ne [int]$taskSequence.hz) { throw 'Initial step or rate mismatch.' }
    if ($CollisionReview -and $taskStatus.collisionGeometry -ne 'collision-v2') { throw 'Executable does not support collision-v2.' }
    if ($taskSetup -and $taskStatus.initialConditions -ne 'setup-v1') { throw 'Executable does not support initial conditions.' }
    if ($taskSetup -and $taskSetup.PSObject.Properties.Name -contains 'boss_state' -and $taskStatus.bossActionSetup -ne 'state-v1') { throw 'Executable does not support Boss action setup.' }
    $taskPerStepCapture = ($taskStatus.PSObject.Properties.Name -contains 'captureSelection') -and $taskStatus.captureSelection -eq 'per-step-v1'
    if ($taskSamplingRequested -and -not $taskPerStepCapture) { throw 'Executable does not support per-step capture selection.' }
    $taskInitial = $taskStatus
    $taskInitial | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $taskRunDir 'initial.json') -Encoding UTF8
    $taskManifestLines = New-Object 'System.Collections.Generic.List[string]'
    $taskManifestLines.Add('step,simulation_seconds,status,filename')
    for ($taskIndex = 0; $taskIndex -lt $taskSteps.Count; ++$taskIndex) {
        $taskStep = $taskSteps[$taskIndex]
        $taskShouldCapture = Test-ShouldCaptureStep $taskIndex
        $taskPayload = @{step=$taskIndex;held=[int]$taskStep.held;extraHeld=[int]$taskStep.extraHeld;move=@([double]$taskStep.move[0],[double]$taskStep.move[1]);observeCollision=$CollisionReview.IsPresent}
        if ($Capture) { $taskPayload.captureStep = [bool]$taskShouldCapture }
        if ($taskIndex -eq 0 -and $taskSetup) { $taskPayload.initialConditions = $taskSetup }
        $taskReply = Send-Request 'qa.fixed_step' $taskPayload "$taskRunId-step-$taskIndex"
        if ($taskReply.reason -or [int]$taskReply.step -ne $taskIndex) { throw "Step $taskIndex was not completed." }
        $taskReplyHasStatus = @($taskReply.PSObject.Properties.Name) -contains 'captureStatus'
        $taskExpectedImage = if ($taskShouldCapture) { '{0:d4}.png' -f $taskIndex } else { '' }
        if ($taskReplyHasStatus) {
            $taskExpectedStatus = if (-not $Capture) { 'disabled' } elseif ($taskShouldCapture) { 'saved' } else { 'skipped' }
            if ($taskReply.captureStatus -ne $taskExpectedStatus) { throw "Unexpected capture status for step $taskIndex." }
            if ($taskReply.captureStatus -eq 'saved') {
                if (-not $taskReply.image -or $taskReply.image -ne $taskExpectedImage) { throw "Unexpected image name for step $taskIndex." }
                if (-not (Test-Path -LiteralPath (Join-Path $taskGameDir $taskReply.image) -PathType Leaf)) { throw "Image missing for step $taskIndex." }
            } elseif ($taskReply.image) { throw "Step $taskIndex was not captured but reported an image." }
        } else {
            if ($Capture -and (-not $taskReply.image -or -not (Test-Path -LiteralPath (Join-Path $taskGameDir $taskReply.image) -PathType Leaf))) { throw "Image missing for step $taskIndex." }
            if (-not $Capture -and $taskReply.image) { throw 'Unexpected image in capture-off run.' }
        }
        if ($Capture) {
            $taskStatusText = if ($taskReplyHasStatus) { [string]$taskReply.captureStatus } else { 'saved' }
            $taskSimSecondsText = ''
            if ($null -ne $taskReply.simulationSeconds) {
                $taskSimSecondsText = ([double]$taskReply.simulationSeconds).ToString('R', [System.Globalization.CultureInfo]::InvariantCulture)
            }
            $taskManifestImage = if ($taskStatusText -eq 'saved') { if ($taskReply.image) { [string]$taskReply.image } else { $taskExpectedImage } } else { '' }
            $taskManifestLines.Add("$taskIndex,$taskSimSecondsText,$taskStatusText,$taskManifestImage")
        }
        $taskCompletedSteps++
        if ($taskIndex -eq 0 -and $WaitAfterFirstStepSeconds -gt 0) {
            $taskBeforeWait = Send-Request 'qa.fixed_status' @{} "$taskRunId-wait-before"
            if ((Get-RemainingMs) -le [int][Math]::Ceiling($WaitAfterFirstStepSeconds * 1000)) { throw 'Not enough time remains for the requested wait observation.' }
            $taskWaitStart = $taskWatch.Elapsed.TotalSeconds
            Start-Sleep -Milliseconds ([int][Math]::Ceiling($WaitAfterFirstStepSeconds * 1000))
            $taskWaitObserved = $taskWatch.Elapsed.TotalSeconds - $taskWaitStart
            $taskAfterWait = Send-Request 'qa.fixed_status' @{} "$taskRunId-wait-after"
            $taskWaitMatched = ($taskBeforeWait | ConvertTo-Json -Compress -Depth 12) -ceq ($taskAfterWait | ConvertTo-Json -Compress -Depth 12)
            [ordered]@{requestedSeconds=$WaitAfterFirstStepSeconds;observedSeconds=$taskWaitObserved;matched=$taskWaitMatched;before=$taskBeforeWait;after=$taskAfterWait} | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $taskRunDir 'wait_observation.json') -Encoding UTF8
            if (-not $taskWaitMatched) { throw 'State changed during the requested wait.' }
        }
    }
    if ($Capture) { [IO.File]::WriteAllLines((Join-Path $taskRunDir 'capture_manifest.csv'), $taskManifestLines, $taskUtf8) }
    $taskFinalStatus = Send-Request 'qa.fixed_status' @{} "$taskRunId-final"
    if ([int]$taskFinalStatus.nextStep -ne $taskSteps.Count -or $taskFinalStatus.pending) { throw 'Final step status mismatch.' }
    if ((Get-FileHash -LiteralPath $taskExecutable -Algorithm SHA256).Hash -ne $taskExeHash) { throw 'Executable changed during the run.' }
    $taskFinalStatus | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $taskRunDir 'final.json') -Encoding UTF8
    $taskQuitReady = Send-Request 'qa.fixed_quit' @{deferExit=$true} "$taskRunId-quit-ready"
    $taskQuitAcknowledged = $taskQuitReady.accepted -eq $true -and $taskQuitReady.exitDeferred -eq $true
    if (-not $taskQuitAcknowledged) { throw 'QA quit preparation was not acknowledged; rebuild Debug.' }
    $taskQuit = [ordered]@{protocolVersion=1;type='request';id="$taskRunId-quit";command='qa.fixed_quit';payload=@{}}
    Write-ProtocolLine @{direction='request';wallSeconds=$taskWatch.Elapsed.TotalSeconds;message=$taskQuit}
    $taskWriter.WriteLine(($taskQuit | ConvertTo-Json -Compress -Depth 8))
    $taskRequests++
    $taskQuitRead = $taskReader.ReadLineAsync()
    if ($taskQuitRead.Wait([Math]::Min(10000, (Get-RemainingMs)))) {
        $taskQuitLine = $taskQuitRead.Result
        if (-not [string]::IsNullOrWhiteSpace($taskQuitLine)) {
            $taskQuitReply = $taskQuitLine | ConvertFrom-Json
            Write-ProtocolLine @{direction='response';wallSeconds=$taskWatch.Elapsed.TotalSeconds;message=$taskQuitReply}
            if ($taskQuitReply.id -ne "$taskRunId-quit" -or -not $taskQuitReply.ok -or -not $taskQuitReply.payload.accepted) { throw 'Invalid exit response.' }
        }
    }
    $taskNaturalExit = $taskProc.WaitForExit([Math]::Min(10000, (Get-RemainingMs)))
    if (-not $taskNaturalExit) { throw 'QA process did not exit after quit.' }
    $taskExitCode = $taskProc.ExitCode
    if ($taskExitCode -ne 0) { throw "QA process exited $taskExitCode." }
    $taskStateRows = @(Import-Csv -LiteralPath (Join-Path $taskGameDir 'states.csv'))
    $taskStepRows = @(Import-Csv -LiteralPath (Join-Path $taskGameDir 'fixed_steps.csv'))
    if ($taskStateRows.Count -ne $taskSteps.Count -or $taskStepRows.Count -ne $taskSteps.Count) { throw 'State or step row count mismatch.' }
    for ($taskIndex = 0; $taskIndex -lt $taskSteps.Count; ++$taskIndex) {
        if ([int]$taskStateRows[$taskIndex].frame -ne $taskIndex -or [int]$taskStepRows[$taskIndex].step -ne $taskIndex) { throw 'State and step order mismatch.' }
    }
    $taskImageCount = @(Get-ChildItem -LiteralPath $taskGameDir -Filter '*.png' -File).Count
    if (($Capture -and $taskImageCount -ne $taskExpectedCaptureCount) -or (-not $Capture -and $taskImageCount -ne 0)) { throw 'Image count mismatch.' }
    if ($Capture) {
        $taskManifestPath = Join-Path $taskRunDir 'capture_manifest.csv'
        if (-not (Test-Path -LiteralPath $taskManifestPath -PathType Leaf)) { throw 'Capture manifest is missing.' }
        $taskManifestRows = @(Import-Csv -LiteralPath $taskManifestPath)
        if ($taskManifestRows.Count -ne $taskSteps.Count) { throw 'Capture manifest row count mismatch.' }
        for ($taskIndex = 0; $taskIndex -lt $taskSteps.Count; ++$taskIndex) {
            if ([int]$taskManifestRows[$taskIndex].step -ne $taskIndex) { throw 'Capture manifest step order mismatch.' }
        }
        $taskManifestSaved = @($taskManifestRows | Where-Object { $_.status -eq 'saved' })
        if ($taskManifestSaved.Count -ne $taskExpectedCaptureCount) { throw 'Capture manifest saved count mismatch.' }
        foreach ($taskRow in $taskManifestRows) {
            if ($taskRow.status -eq 'saved') {
                if (-not $taskRow.filename -or -not (Test-Path -LiteralPath (Join-Path $taskGameDir $taskRow.filename) -PathType Leaf)) { throw 'Capture manifest references a missing image.' }
            } elseif ($taskRow.filename) { throw 'Capture manifest claims an image for an unsaved step.' }
        }
    }
    $taskOutcome = 'completed'
}
catch { $taskError = $_.Exception.Message }
finally {
    if ($taskWriter) { $taskWriter.Dispose() }
    if ($taskReader) { $taskReader.Dispose() }
    if ($taskPipe) { $taskPipe.Dispose() }
    if ($taskProc) {
        $taskProc.Refresh()
        if (-not $taskProc.HasExited) {
            if ($taskProc.StartTime.ToUniversalTime() -eq $taskProcessStart) {
                $taskProc.Kill()
                $taskProc.WaitForExit(5000) | Out-Null
            } else { $taskError += ' Process identity changed; left untouched.' }
        }
    }
    $taskFinished = [DateTimeOffset]::UtcNow
    $taskSummary = [ordered]@{outcome=$taskOutcome;error=$taskError;runId=$taskRunId;processId=$(if($taskProc){$taskProc.Id}else{$null});ownerVerified=$taskVerifiedOwner;configuration='Debug';exeSha256=$taskExeHash;sequenceSha256=$taskSequenceHash;stepsRequested=$taskSteps.Count;stepsCompleted=$taskCompletedSteps;hz=[int]$taskSequence.hz;seed=0;capture=$Capture.IsPresent;viewMode=$ViewMode;wallDeadlineSeconds=$TimeoutSeconds;wallSeconds=$taskWatch.Elapsed.TotalSeconds;waitRequestedSeconds=$WaitAfterFirstStepSeconds;waitObservedSeconds=$taskWaitObserved;waitStateMatched=$taskWaitMatched;startedUtc=$taskStarted.ToString('o');finishedUtc=$taskFinished.ToString('o');processNaturalExit=$taskNaturalExit;processExitCode=$taskExitCode;quitAcknowledged=$taskQuitAcknowledged;requests=$taskRequests;nativeInputSent=$false;foregroundRequested=$false;displayWakeRequested=$false;directory=$taskRunDir}
    $taskSummary['frameMarker'] = if ($taskInitial) { $taskInitial.frameMarker } else { $null }
    $taskSummary['collisionReview'] = $CollisionReview.IsPresent
    $taskSummary['captureEveryNSteps'] = $CaptureEveryNSteps
    $taskSummary['captureImportantRanges'] = $taskImportantRanges
    $taskSummary['captureExpectedCount'] = $taskExpectedCaptureCount
    $taskSummary['collisionGeometry'] = if ($taskInitial) { $taskInitial.collisionGeometry } else { $null }
    $taskSummary['quitAcknowledgementPhase'] = 'prepare-before-exit'
    $taskSummary | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $taskRunDir 'summary.json') -Encoding UTF8
}
$taskSummary | ConvertTo-Json -Compress -Depth 12
if ($taskOutcome -ne 'completed') { exit 1 }
