# Build both configurations, capture the game window, and close only this run's game.
param(
    [string]$ProjectRoot = (Split-Path -Parent $PSScriptRoot),
    [string]$OutputRoot,
    [ValidateRange(1, 60)][int]$StartupSeconds = 8,
    [ValidateRange(1, 30)][int]$CloseTimeoutSeconds = 10
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = [System.IO.Path]::GetFullPath($ProjectRoot)
if (-not (Test-Path -LiteralPath (Join-Path $ProjectRoot 'DirectX12.vcxproj'))) {
    throw 'ProjectRoot must contain DirectX12.vcxproj.'
}
if (-not $OutputRoot) {
    $OutputRoot = Join-Path (Split-Path -Parent $ProjectRoot) '.ai-project\technical\verification'
}
$runDirectory = Join-Path $OutputRoot ([DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ'))
[void][System.IO.Directory]::CreateDirectory($runDirectory)
$resultPath = Join-Path $runDirectory 'result.json'
$result = [ordered]@{
    StartedUtc = [DateTime]::UtcNow.ToString('o')
    RunnerProcessId = $PID
    EndedUtc = $null
    ProjectRoot = $ProjectRoot
    RunDirectory = $runDirectory
    Status = 'running'
    ExitCode = 1
    Builds = @()
    Startup = [ordered]@{ Status = 'not_run'; Configuration = 'Debug'; ProcessId = $null }
    Capture = [ordered]@{ Status = 'not_run' }
    Shutdown = [ordered]@{ Status = 'not_run' }
    Error = $null
    AnimationVerification = 'not_performed; a startup screenshot does not establish smooth animation'
}
$gameProcess = $null
$ownedProcess = $false
$verificationExitCode = 1
function Save-Result {
    [System.IO.File]::WriteAllText($resultPath, ($result | ConvertTo-Json -Depth 8),
        [System.Text.UTF8Encoding]::new($true))
}

try {
    Save-Result
    $existing = @(Get-Process -Name DirectX12 -ErrorAction SilentlyContinue)
    if ($existing.Count -gt 0) {
        $result.Status = 'blocked_existing_game'
        $result.Error = 'Existing game process(es): ' + (($existing | ForEach-Object { $_.Id }) -join ', ')
        $verificationExitCode = 3
    } else {
        $buildScript = Join-Path $ProjectRoot 'scripts\build.ps1'
        $buildShell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
        $buildFailed = $false
        foreach ($configuration in @('Debug', 'Release')) {
            $stdoutPath = Join-Path $runDirectory ("build-$configuration.log")
            $stderrPath = Join-Path $runDirectory ("build-$configuration.stderr.log")
            Write-Output "[verify] Building $configuration|x64"
            $quotedBuildScript = "'" + $buildScript.Replace("'", "''") + "'"
            $buildCommand = '[Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false); ' +
                '$OutputEncoding = [Console]::OutputEncoding; & ' + $quotedBuildScript +
                ' -Configuration ' + $configuration + ' -Platform x64; exit $LASTEXITCODE'
            $buildProcess = Start-Process -FilePath $buildShell -WindowStyle Hidden -PassThru `
                -WorkingDirectory $ProjectRoot -ArgumentList @('-NoProfile', '-Command', ('"' + $buildCommand + '"')) `
                -RedirectStandardOutput $stdoutPath -RedirectStandardError $stderrPath
            $null = $buildProcess.Handle
            $buildProcess.WaitForExit()
            $buildProcess.Refresh()
            $buildText = [System.IO.File]::ReadAllText($stdoutPath)
            $diagnosticText = $buildText + [System.IO.File]::ReadAllText($stderrPath)
            $errorDiagnostics = [regex]::Matches($diagnosticText, '(?im)\berror\s+[A-Z]+\d+\s*:').Count
            $warningDiagnostics = [regex]::Matches($diagnosticText, '(?im)\bwarning\s+[A-Z]+\d+\s*:').Count
            $errors = [regex]::Match($buildText, '(?m)^Errors:\s*(\d+)\s*$')
            $warnings = [regex]::Match($buildText, '(?m)^Warnings:\s*(\d+)\s*$')
            $summaryExit = [regex]::Match($buildText, '(?m)^Exit code:\s*(-?\d+)\s*$')
            $errorCount = $null
            $warningCount = $null
            if ($errors.Success) { $errorCount = [int]$errors.Groups[1].Value }
            if ($warnings.Success) { $warningCount = [int]$warnings.Groups[1].Value }
            $passed = $buildProcess.ExitCode -eq 0 -and $errors.Success -and $warnings.Success -and
                $summaryExit.Success -and [int]$summaryExit.Groups[1].Value -eq 0 -and
                $errorCount -eq 0 -and $warningCount -eq 0 -and
                $errorDiagnostics -eq 0 -and $warningDiagnostics -eq 0
            $result.Builds += [ordered]@{
                Configuration = $configuration; Platform = 'x64'; ExitCode = $buildProcess.ExitCode
                Errors = $errorCount; Warnings = $warningCount; Passed = $passed
                ErrorDiagnostics = $errorDiagnostics; WarningDiagnostics = $warningDiagnostics
                Log = $stdoutPath; StderrLog = $stderrPath
            }
            Save-Result
            Write-Output "[verify] $configuration exit=$($buildProcess.ExitCode) errors=$errorCount warnings=$warningCount"
            if (-not $passed) { $buildFailed = $true }
        }
        if ($buildFailed) {
            $result.Status = 'build_failed'
            $result.Error = 'Both zero-warning builds must pass before startup.'
            $verificationExitCode = 2
        } else {
            if (@(Get-Process -Name DirectX12 -ErrorAction SilentlyContinue).Count -gt 0) {
                $verificationExitCode = 3
                throw 'A game appeared during the build; startup was not attempted.'
            }
            $exePath = Join-Path $ProjectRoot 'x64\Debug\DirectX12.exe'
            $result.Startup.Executable = $exePath
            $result.Startup.ExecutableSha256 = (Get-FileHash -LiteralPath $exePath -Algorithm SHA256).Hash
            $gameProcess = Start-Process -FilePath $exePath -WorkingDirectory $ProjectRoot -PassThru
            $ownedProcess = $true
            $result.Startup.ProcessId = $gameProcess.Id
            $result.Startup.ProcessStartUtc = $gameProcess.StartTime.ToUniversalTime().ToString('o')
            $result.Startup.Status = 'running'
            Save-Result
            Write-Output "[verify] Started owned game pid=$($gameProcess.Id)"
            if ($gameProcess.WaitForExit($StartupSeconds * 1000)) {
                $result.Startup.Status = 'exited_early'
                $result.Startup.ExitCode = $gameProcess.ExitCode
                throw "Game exited before ${StartupSeconds}s startup check."
            }
            $gameProcess.Refresh()
            if ($gameProcess.Path -ne $exePath) { throw 'Game executable identity mismatch.' }
            $result.Startup.Status = 'survived'
            $result.Startup.Seconds = $StartupSeconds
            Add-Type -AssemblyName System.Drawing
            if (-not ('VerificationWindowCapture' -as [type])) {
                Add-Type @'
public static class VerificationWindowCapture {
    [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)]
    public struct Rect { public int Left, Top, Right, Bottom; }
    [System.Runtime.InteropServices.DllImport("user32.dll", SetLastError=true)]
    public static extern bool GetClientRect(System.IntPtr window, out Rect rect);
    [System.Runtime.InteropServices.DllImport("user32.dll", SetLastError=true)]
    public static extern bool PrintWindow(System.IntPtr window, System.IntPtr dc, uint flags);
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    public static extern uint GetWindowThreadProcessId(System.IntPtr window, out uint processId);
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    public static extern bool IsWindowVisible(System.IntPtr window);
}
'@
            }
            $window = $gameProcess.MainWindowHandle
            [uint32]$windowOwner = 0
            [void][VerificationWindowCapture]::GetWindowThreadProcessId($window, [ref]$windowOwner)
            if ($window -eq 0 -or $windowOwner -ne $gameProcess.Id -or
                -not [VerificationWindowCapture]::IsWindowVisible($window)) {
                throw 'Owned game has no visible window.'
            }
            $rect = New-Object VerificationWindowCapture+Rect
            if (-not [VerificationWindowCapture]::GetClientRect($window, [ref]$rect) -or
                $rect.Right -le 0 -or $rect.Bottom -le 0) { throw 'Invalid game client bounds.' }
            $imagePath = Join-Path $runDirectory 'startup.png'
            $bitmap = New-Object System.Drawing.Bitmap($rect.Right, $rect.Bottom)
            $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
            try {
                $dc = $graphics.GetHdc()
                try { $captured = [VerificationWindowCapture]::PrintWindow($window, $dc, 3) }
                finally { $graphics.ReleaseHdc($dc) }
                if (-not $captured) { throw 'PrintWindow failed for the owned game.' }
                $bitmap.Save($imagePath, [System.Drawing.Imaging.ImageFormat]::Png)
            } finally { $graphics.Dispose(); $bitmap.Dispose() }
            $result.Capture = [ordered]@{
                Status = 'captured'; Image = $imagePath; Utc = [DateTime]::UtcNow.ToString('o')
                Method = 'PrintWindow game client only'; WindowHandle = $window.ToInt64()
                Width = $rect.Right; Height = $rect.Bottom; VisualReview = 'pending'
            }
            $result.Status = 'startup_and_capture_passed'
            $verificationExitCode = 0
            Write-Output "[verify] Captured $imagePath"
        }
    }
} catch {
    $result.Status = 'failed'
    $result.Error = $_.Exception.Message
    if ($verificationExitCode -ne 3) { $verificationExitCode = 1 }
} finally {
    if ($ownedProcess -and $gameProcess) {
        $gameProcess.Refresh()
        if ($gameProcess.HasExited) {
            $result.Shutdown = [ordered]@{ Status = 'already_exited'; ExitCode = $gameProcess.ExitCode }
        } else {
            $closeSent = $gameProcess.CloseMainWindow()
            if ($closeSent -and $gameProcess.WaitForExit($CloseTimeoutSeconds * 1000)) {
                $result.Shutdown = [ordered]@{ Status = 'closed_normally'; ExitCode = $gameProcess.ExitCode }
                if ($gameProcess.ExitCode -ne 0 -and $verificationExitCode -eq 0) {
                    $result.Error = 'Game returned a nonzero exit code during normal shutdown.'
                    $verificationExitCode = 1
                }
            } else {
                $result.Shutdown = [ordered]@{ Status = 'left_running'; ProcessId = $gameProcess.Id }
                $result.Error = 'Normal close did not finish; the owned game was left running.'
                $verificationExitCode = 1
            }
        }
    }
    $result.ExitCode = $verificationExitCode
    $result.EndedUtc = [DateTime]::UtcNow.ToString('o')
    if ($verificationExitCode -eq 0) { $result.Status = 'passed' }
    elseif ($result.Status -eq 'startup_and_capture_passed') { $result.Status = 'failed' }
    Save-Result
    Write-Output "[verify] status=$($result.Status) exit=$verificationExitCode result=$resultPath"
}
exit $verificationExitCode
