# DebugBridgeサーバーへの疎通確認クライアント(ServerSmokeHarness.cppから起動される).
# パラメータ: -PipeName <名前> -ResultsPath <結果CSV>
# handshake/ping/runtime_info/snapshot/list_commands/demo.echo正常系・不正パラメータ/未知コマンドを
# 順に検証し、各行をResultsPathへ追記。最後に「ALL PASS」または「SMOKE FAIL」を出力する.

param(
    [Parameter(Mandatory = $true)][string]$PipeName,
    [Parameter(Mandatory = $true)][string]$ResultsPath
)

$ErrorActionPreference = 'Stop'

function Write-Result([string]$Line)
{
    $Line | Out-File -FilePath $ResultsPath -Append -Encoding utf8
    Write-Host $Line
}

$pipe = $null
$writer = $null
$reader = $null

try
{
    $pipe = [System.IO.Pipes.NamedPipeClientStream]::new('.', $PipeName, [System.IO.Pipes.PipeDirection]::InOut)
    $pipe.Connect(2000)

    $writer = [System.IO.StreamWriter]::new($pipe)
    $writer.AutoFlush = $true
    $reader = [System.IO.StreamReader]::new($pipe)

    $script:failed = 0

    function Send-Receive([hashtable]$Message, [string]$Stage)
    {
        $writer.WriteLine(($Message | ConvertTo-Json -Compress -Depth 6))
        $line = $reader.ReadLine()
        if (-not $line) { throw "[$Stage] no response" }
        return ($line | ConvertFrom-Json)
    }

    # 1. handshake
    $r1 = Send-Receive @{ protocolVersion = 1; type = 'request'; id = 'h1'; command = 'handshake' } 'handshake'
    if ($r1.id -ne 'h1') { throw "handshake: id mismatch" }
    if (-not $r1.ok) { throw "handshake failed" }
    if ($r1.payload.server -ne 'SenzanGame') { throw "handshake payload mismatch" }
    if (@($r1.payload.commands) -notcontains 'demo.echo') { throw "handshake: demo.echo not registered" }

    # 2. ping
    $r2 = Send-Receive @{ protocolVersion = 1; type = 'request'; id = 'p1'; command = 'ping' } 'ping'
    if (-not $r2.ok) { throw "ping failed" }
    if ($r2.payload.pong -ne $true) { throw "ping payload mismatch" }

    # 3. list_commands
    $r3 = Send-Receive @{ protocolVersion = 1; type = 'request'; id = 'lc1'; command = 'protocol.list_commands' } 'list_commands'
    if (-not $r3.ok) { throw "list_commands failed" }
    $names = @($r3.payload.commands | ForEach-Object { $_.name })
    foreach ($expected in @('handshake', 'ping', 'demo.echo', 'protocol.list_commands'))
    {
        if ($names -notcontains $expected) { throw "list_commands missing: $expected" }
    }

    # 4. demo.echo 正常系
    $r4 = Send-Receive @{ protocolVersion = 1; type = 'request'; id = 'de1'; command = 'demo.echo'; payload = @{ text = 'hello' } } 'demo.echo'
    if ($r4.payload.echo -ne 'hello') { throw "demo.echo payload mismatch" }

    # 5. demo.echo 不正パラメータ
    $r5 = Send-Receive @{ protocolVersion = 1; type = 'request'; id = 'de2'; command = 'demo.echo' } 'demo.echo.invalid'
    if ($r5.error.code -ne 'E_INVALID_PARAMS') { throw "invalid params error expected, got: $($r5.error.code)" }

    # 6. runtime info
    $r6 = Send-Receive @{ protocolVersion = 1; type = 'request'; id = 'ri1'; command = 'bridge.get_runtime_info' } 'runtime_info'
    if (-not $r6.ok) { throw "runtime info failed" }
    if ($r6.payload.player.hp -le 0) { throw "player hp missing" }
    if ($r6.payload.boss.hp -le 0) { throw "boss hp missing" }
    if ($r6.payload.timeScale -ne 1.0) { throw "timescale mismatch" }

    # 7. snapshot
    $r7 = Send-Receive @{ protocolVersion = 1; type = 'request'; id = 's1'; command = 'debugbridge.get_snapshot' } 'snapshot'
    if (-not $r7.payload.snapshot) { throw "snapshot flag missing" }

    # 8. 未知コマンド(ゲームは落ちてはいけない)
    $r8 = Send-Receive @{ protocolVersion = 1; type = 'request'; id = 'u1'; command = 'combat.hoge' } 'unknown_command'
    if ($r8.error.code -ne 'E_UNKNOWN_COMMAND') { throw "unknown command error expected" }

    # 9. エラー後もpingが通ること
    $r9 = Send-Receive @{ protocolVersion = 1; type = 'request'; id = 'p2'; command = 'ping' } 'post_error_ping'
    if (-not $r9.ok) { throw "post-error ping failed" }

    foreach ($stage in @('handshake','ping','list_commands','demo.echo','demo.echo.invalid','runtime_info','snapshot','unknown_command','post_error_ping'))
    {
        Write-Result "[PASS] ps.$stage"
    }
    Write-Result "ALL PASS"
}
catch
{
    Write-Result ("[FAIL] ps.client — " + $_.Exception.Message)
    "SMOKE FAIL"
    exit 1
}
finally
{
    if ($writer) { $writer.Dispose() }
    if ($reader) { $reader.Dispose() }
    if ($pipe)   { $pipe.Dispose() }
}
