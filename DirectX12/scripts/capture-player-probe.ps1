param([switch]$IsolateDamage, [switch]$Movement, [switch]$DodgeOnly, [switch]$CombatDodge, [switch]$ParryOnly, [switch]$HitOnly, [switch]$DodgeContact, [switch]$ContactControl, [switch]$FootOnly, [switch]$SpecialOnly, [switch]$SpecialContact, [ValidateRange(1, 3600)][int]$TimeoutSeconds = 120)

$ErrorActionPreference = 'Stop'
if ($SpecialContact -and !$SpecialOnly) { throw 'SpecialContact requires SpecialOnly.' }
if ($SpecialOnly -and ($IsolateDamage -or $Movement -or $DodgeOnly -or $CombatDodge -or $ParryOnly -or $HitOnly -or $DodgeContact -or $ContactControl -or $FootOnly)) { throw 'SpecialOnly requires its own input sequence and normal damage.' }
if ($FootOnly -and ($Movement -or $DodgeOnly -or $CombatDodge -or $ParryOnly -or $HitOnly -or $DodgeContact -or $ContactControl)) { throw 'FootOnly requires its own input sequence.' }
if ($ContactControl -and !$DodgeContact) { throw 'ContactControl requires DodgeContact.' }
if ($DodgeContact) {
    if ($IsolateDamage -or $Movement -or $DodgeOnly -or $ParryOnly -or $HitOnly) { throw 'DodgeContact requires normal damage and its own input sequence.' }
    $CombatDodge = [switch]$true
}
if ($HitOnly -and ($IsolateDamage -or $Movement -or $DodgeOnly -or $CombatDodge -or $ParryOnly)) { throw 'HitOnly requires normal damage and its own input sequence.' }
if ($CombatDodge -and ($IsolateDamage -or $Movement -or $DodgeOnly -or $ParryOnly)) { throw 'CombatDodge requires normal damage and its own input sequence.' }
if ($ParryOnly -and ($IsolateDamage -or $Movement -or $DodgeOnly)) { throw 'ParryOnly requires normal damage and its own input sequence.' }
$projectPath = Split-Path -Parent $PSScriptRoot
$repositoryPath = Split-Path -Parent $projectPath
$executablePath = Join-Path $projectPath 'x64/Debug/DirectX12.exe'
if (Get-Process -Name DirectX12 -ErrorAction SilentlyContinue) {
    throw 'An existing game process is running; leave it untouched.'
}
$capturePath = Join-Path $repositoryPath ('.ai-project/technical/evidence/player_gameplay_' + (Get-Date -Format 'yyyyMMdd_HHmmss_fff'))
New-Item -ItemType Directory -Path $capturePath | Out-Null
$previousValue = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE', 'Process')
$previousIsolation = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE_ISOLATE', 'Process')
$previousMovement = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE_MOVEMENT', 'Process')
$previousTrace = [Environment]::GetEnvironmentVariable('SENZAN_FACING_TRACE', 'Process')
$previousFootTrace = [Environment]::GetEnvironmentVariable('SENZAN_FOOT_TRACE', 'Process')
$previousFootProbe = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE_FEET', 'Process')
$previousSpecial = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE_SPECIAL', 'Process')
$previousSpecialContact = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE_SPECIAL_CONTACT', 'Process')
$previousDodge = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE_DODGE', 'Process')
$previousCombatDodge = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE_COMBAT_DODGE', 'Process')
$previousParry = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE_PARRY', 'Process')
$previousHit = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE_HIT', 'Process')
$previousContact = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE_CONTACT', 'Process')
$previousContactControl = [Environment]::GetEnvironmentVariable('SENZAN_PLAYER_PROBE_CONTACT_CONTROL', 'Process')
$probeProcess = $null
$probeStartTime = $null
$probeWatch = [Diagnostics.Stopwatch]::StartNew()
try {
    try {
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE', $capturePath, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_ISOLATE', $(if ($IsolateDamage) { '1' } else { $null }), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_MOVEMENT', $(if ($Movement -or $DodgeOnly -or $ParryOnly -or $HitOnly -or $FootOnly -or $SpecialOnly) { '1' } else { $null }), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_SPECIAL', $(if ($SpecialOnly) { '1' } else { $null }), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_SPECIAL_CONTACT', $(if ($SpecialContact) { '1' } else { $null }), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_FEET', $(if ($FootOnly) { '1' } else { $null }), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_DODGE', $(if ($DodgeOnly) { '1' } else { $null }), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_COMBAT_DODGE', $(if ($CombatDodge) { '1' } else { $null }), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_PARRY', $(if ($ParryOnly -or $HitOnly) { '1' } else { $null }), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_HIT', $(if ($HitOnly) { '1' } else { $null }), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_CONTACT', $(if ($DodgeContact) { '1' } else { $null }), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_CONTACT_CONTROL', $(if ($ContactControl) { '1' } else { $null }), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_FACING_TRACE', (Join-Path $capturePath 'facing.csv'), 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_FOOT_TRACE', (Join-Path $capturePath 'feet.csv'), 'Process')
        $probeProcess = Start-Process -FilePath $executablePath -WorkingDirectory $projectPath -WindowStyle Hidden -PassThru `
            -RedirectStandardOutput (Join-Path $capturePath 'stdout.log') -RedirectStandardError (Join-Path $capturePath 'stderr.log')
        $probeHandle = $probeProcess.Handle
        $probeStartTime = $probeProcess.StartTime.ToUniversalTime()
    }
    finally {
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE', $previousValue, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_ISOLATE', $previousIsolation, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_MOVEMENT', $previousMovement, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_FACING_TRACE', $previousTrace, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_FOOT_TRACE', $previousFootTrace, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_FEET', $previousFootProbe, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_SPECIAL', $previousSpecial, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_SPECIAL_CONTACT', $previousSpecialContact, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_DODGE', $previousDodge, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_COMBAT_DODGE', $previousCombatDodge, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_PARRY', $previousParry, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_HIT', $previousHit, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_CONTACT', $previousContact, 'Process')
        [Environment]::SetEnvironmentVariable('SENZAN_PLAYER_PROBE_CONTACT_CONTROL', $previousContactControl, 'Process')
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
        if ($captureResult -notmatch '^complete(?:[:\r\n]|$)') { throw 'Player capture did not complete.' }
    }
    else { throw 'Game exited without a capture result.' }
    if ($probeProcess.ExitCode -ne 0) { throw 'Player probe failed.' }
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
