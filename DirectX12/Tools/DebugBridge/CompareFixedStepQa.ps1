param(
    [Parameter(Mandatory=$true)][string]$RunA,
    [Parameter(Mandatory=$true)][string]$RunB
)
$ErrorActionPreference = 'Stop'
function Test-FiniteNumber([object]$Value) {
    [double]$number = 0
    return ($null -ne $Value -and
        [double]::TryParse([string]$Value, [Globalization.NumberStyles]::Float,
            [Globalization.CultureInfo]::InvariantCulture, [ref]$number) -and
        -not [double]::IsNaN($number) -and -not [double]::IsInfinity($number))
}
if (-not (Get-Command Get-FileHash -ErrorAction SilentlyContinue)) {
    Import-Module (Join-Path $PSHOME 'Modules\Microsoft.PowerShell.Utility\Microsoft.PowerShell.Utility.psd1') -Force
}
$taskDirs = @((Resolve-Path -LiteralPath $RunA).Path, (Resolve-Path -LiteralPath $RunB).Path)
if ($taskDirs[0] -eq $taskDirs[1]) { throw 'Two distinct run directories are required.' }
$taskSummaries = @()
$taskInitials = @()
$taskStates = @()
$taskSteps = @()
$taskIssues = New-Object 'System.Collections.Generic.List[string]'
foreach ($taskDir in $taskDirs) {
    $taskSummary = Get-Content -LiteralPath (Join-Path $taskDir 'summary.json') -Raw | ConvertFrom-Json
    $taskInitial = Get-Content -LiteralPath (Join-Path $taskDir 'initial.json') -Raw | ConvertFrom-Json
    if ($taskSummary.outcome -ne 'completed') { $taskIssues.Add('run_not_completed') }
    if ([int]$taskSummary.stepsCompleted -lt 1 -or [int]$taskSummary.stepsCompleted -ne [int]$taskSummary.stepsRequested) { $taskIssues.Add('incomplete_step_count') }
    $taskSequenceFile = Join-Path $taskDir 'sequence.json'
    if ((Get-FileHash -LiteralPath $taskSequenceFile -Algorithm SHA256).Hash -ne $taskSummary.sequenceSha256) { $taskIssues.Add('sequence_file_hash') }
    $taskSequence = Get-Content -LiteralPath $taskSequenceFile -Raw | ConvertFrom-Json
    if (@($taskSequence.steps).Count -ne [int]$taskSummary.stepsRequested -or [int]$taskSequence.hz -ne [int]$taskSummary.hz) { $taskIssues.Add('sequence_content') }
    $taskSummaries += $taskSummary
    $taskInitials += $taskInitial
    $taskStates += ,@(Import-Csv -LiteralPath (Join-Path $taskDir 'game/states.csv'))
    $taskSteps += ,@(Import-Csv -LiteralPath (Join-Path $taskDir 'game/fixed_steps.csv'))
    if ($taskSummary.capture) {
        $taskCaptures = @(Import-Csv -LiteralPath (Join-Path $taskDir 'game/captures.csv'))
        if ($taskCaptures.Count -ne $taskSummary.stepsCompleted) { $taskIssues.Add('capture_count') }
        for ($taskIndex = 0; $taskIndex -lt $taskCaptures.Count; ++$taskIndex) {
            $taskName = '{0:D4}.png' -f $taskIndex
            if ([int]$taskCaptures[$taskIndex].frame -ne $taskIndex -or $taskCaptures[$taskIndex].filename -ne $taskName -or -not (Test-Path -LiteralPath (Join-Path $taskDir "game/$taskName") -PathType Leaf)) { $taskIssues.Add("image_mapping_$taskIndex") }
            if (-not (Test-FiniteNumber $taskCaptures[$taskIndex].elapsed)) { $taskIssues.Add("image_time_nonfinite_$taskIndex") }
            if ($taskIndex -lt $taskSteps[-1].Count -and -not (Test-FiniteNumber $taskSteps[-1][$taskIndex].simulation_seconds)) { $taskIssues.Add("step_time_nonfinite_$taskIndex") }
            if ($taskIndex -lt $taskSteps[-1].Count -and [Math]::Abs([double]$taskCaptures[$taskIndex].elapsed - [double]$taskSteps[-1][$taskIndex].simulation_seconds) -gt 0.000001) { $taskIssues.Add("image_time_$taskIndex") }
        }
    }
}
foreach ($taskField in @('exeSha256','sequenceSha256','stepsRequested','stepsCompleted','hz','seed')) {
    if ($taskSummaries[0].$taskField -ne $taskSummaries[1].$taskField) { $taskIssues.Add("summary_$taskField") }
}
if ($taskSummaries[0].capture -eq $taskSummaries[1].capture) { $taskIssues.Add('capture_conditions_not_distinct') }
foreach ($taskField in @('warmupSteps','hz','seed','nextStep','simulationSeconds','timeScale','timeScaleRemaining','player','boss')) {
    if (-not $taskInitials[0].PSObject.Properties[$taskField] -or -not $taskInitials[1].PSObject.Properties[$taskField]) { $taskIssues.Add("initial_missing_$taskField"); continue }
    if ($taskField -notin @('player', 'boss') -and
        (-not (Test-FiniteNumber $taskInitials[0].$taskField) -or -not (Test-FiniteNumber $taskInitials[1].$taskField))) { $taskIssues.Add("initial_nonfinite_$taskField") }
    $taskValueA = ConvertTo-Json -InputObject $taskInitials[0].$taskField -Compress -Depth 12
    $taskValueB = ConvertTo-Json -InputObject $taskInitials[1].$taskField -Compress -Depth 12
    if ($taskValueA -cne $taskValueB) { $taskIssues.Add("initial_$taskField") }
}
if ($taskStates[0].Count -ne $taskStates[1].Count -or $taskSteps[0].Count -ne $taskSteps[1].Count -or $taskStates[0].Count -ne $taskSummaries[0].stepsCompleted -or $taskSteps[0].Count -ne $taskSummaries[0].stepsCompleted) {
    $taskIssues.Add('row_counts')
} else {
    for ($taskIndex = 0; $taskIndex -lt $taskStates[0].Count; ++$taskIndex) {
        foreach ($taskRunIndex in 0..1) {
            foreach ($taskField in @('frame','elapsed','simulation_dt','input_x','input_y','held','state','clip_time','playback_speed','x','y','z','yaw','hp','boss_hp')) {
                if (-not $taskStates[$taskRunIndex][$taskIndex].PSObject.Properties[$taskField]) { $taskIssues.Add("state_${taskRunIndex}_${taskIndex}_missing_$taskField") }
                elseif (-not (Test-FiniteNumber $taskStates[$taskRunIndex][$taskIndex].$taskField)) { $taskIssues.Add("state_${taskRunIndex}_${taskIndex}_nonfinite_$taskField") }
            }
        }
        if ([int]$taskStates[0][$taskIndex].frame -ne $taskIndex -or [int]$taskStates[1][$taskIndex].frame -ne $taskIndex) { $taskIssues.Add("state_index_$taskIndex") }
        if (($taskStates[0][$taskIndex] | ConvertTo-Json -Compress) -cne ($taskStates[1][$taskIndex] | ConvertTo-Json -Compress)) { $taskIssues.Add("state_$taskIndex") }
        foreach ($taskRunIndex in 0..1) {
            if ([int]$taskSteps[$taskRunIndex][$taskIndex].step -ne $taskIndex -or
                [Math]::Abs([double]$taskStates[$taskRunIndex][$taskIndex].elapsed - [double]$taskSteps[$taskRunIndex][$taskIndex].simulation_seconds) -gt 0.000001 -or
                [Math]::Abs([double]$taskStates[$taskRunIndex][$taskIndex].simulation_dt - [double]$taskSteps[$taskRunIndex][$taskIndex].game_dt) -gt 0.000001) { $taskIssues.Add("state_step_alignment_${taskRunIndex}_$taskIndex") }
        }
        foreach ($taskField in @('step','simulation_seconds','game_dt','held','extra_held','move_x','move_y','down_mask','press_mask','up_mask','player_combo','player_ult','player_attack_active','player_damage_active','boss_state','boss_x','boss_y','boss_z','boss_clip_time','boss_attack_active','boss_damage_active','time_scale','time_scale_remaining')) {
            if (-not $taskSteps[0][$taskIndex].PSObject.Properties[$taskField] -or -not $taskSteps[1][$taskIndex].PSObject.Properties[$taskField]) { $taskIssues.Add("step_${taskIndex}_missing_$taskField"); continue }
            if (-not (Test-FiniteNumber $taskSteps[0][$taskIndex].$taskField) -or -not (Test-FiniteNumber $taskSteps[1][$taskIndex].$taskField)) { $taskIssues.Add("step_${taskIndex}_nonfinite_$taskField"); continue }
            if ($taskSteps[0][$taskIndex].$taskField -cne $taskSteps[1][$taskIndex].$taskField) { $taskIssues.Add("step_${taskIndex}_$taskField") }
        }
    }
}
$taskResult = [ordered]@{matched=($taskIssues.Count -eq 0);issues=@($taskIssues);runA=$taskDirs[0];runB=$taskDirs[1];stepsA=$taskStates[0].Count;stepsB=$taskStates[1].Count;scope='Compare recorded initial state, simulation/input/state rows, and image file naming. Does not independently prove pixel-to-state timing, paused-world behavior or gameplay quality.'}
$taskResult | ConvertTo-Json -Depth 8
if ($taskIssues.Count -ne 0) { exit 1 }
