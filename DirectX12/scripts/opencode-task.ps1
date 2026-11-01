# opencode-task.ps1 — run the current delegated task via OpenCode's free
# "Muse Spark 1.3 (contributor tier)" model. Stop if the free tier is
# unavailable/rate-limited; never switch to a paid model. Then build and show the diff.
# three-step shape as scripts\codex-task.ps1.
#
# Why this exists: while Meta's Muse Spark 1.3 is offered free of token cost on
# OpenCode Zen (contributor tier), prefer it over Codex. See CLAUDE.md
# ("Invoking the coding agent") for the data-handling constraint that goes with
# this: contributor-tier prompts/output may be used for Meta's training, so this
# script must only ever be pointed at this repo (personal/OSS project) — never at
# company, client, or NDA-covered code.
#
# Usage:
#   powershell -File scripts\opencode-task.ps1
#   powershell -File scripts\opencode-task.ps1 -SkipBuild
#   powershell -File scripts\opencode-task.ps1 -Configuration Release -Platform Win32
#
# This does not commit, push, or move tasks/current.md to tasks/done/ — that stays a
# deliberate step Claude takes after reviewing the output (see CLAUDE.md).

param(
    [switch]$SkipBuild,
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',
    [ValidateSet('x64', 'Win32')]
    [string]$Platform = 'x64',
    [ValidateSet('opencode/muse-spark-1.3-contributor-free')]
    [string]$Model = 'opencode/muse-spark-1.3-contributor-free'
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
Set-Location $repoRoot

$taskFile = Join-Path $repoRoot 'tasks\current.md'
if (-not (Test-Path $taskFile)) {
    Write-Error "tasks\current.md not found. Write the task before invoking the coding agent."
    exit 1
}

# セッション名生成などの軽量処理にも無料モデルを使う.
try {
    $inlineConfig = if ($env:OPENCODE_CONFIG_CONTENT) {
        $env:OPENCODE_CONFIG_CONTENT | ConvertFrom-Json
    } else {
        New-Object PSObject
    }
    $inlineConfig | Add-Member -NotePropertyName model -NotePropertyValue $Model -Force
    $inlineConfig | Add-Member -NotePropertyName small_model -NotePropertyValue $Model -Force
    $env:OPENCODE_CONFIG_CONTENT = $inlineConfig | ConvertTo-Json -Depth 20 -Compress
} catch {
    Write-Error 'OpenCode inline config could not be parsed. Stopping before invoking a model.'
    exit 1
}

# 無料枠の終了/レート制限を示すと思われる兆候(実際に踏んだ表現を見つけ次第この配列へ追記すること.
# 現時点では推測ベースなので広めに拾う).
$rateLimitPatterns = @(
    'rate limit', 'rate-limit', 'ratelimit',
    'quota', 'exceeded', 'too many requests',
    '429', 'insufficient', 'contributor tier', 'free tier',
    'no longer available', 'not available for this model'
)

Write-Host '=== 1/3: OpenCode implementation (Muse Spark 1.3, contributor free tier) ==='
Write-Host "Model: $Model"

$prompt = "tasks/current.md を読み、AGENTS.md のルールに従って現在のタスクを実装してください。" +
    "完了したらAGENTS.mdの「Completion report」に書かれている項目(変更ファイル・実装内容・" +
    "ビルド結果・テスト結果・未解決の問題・レビューしてほしい点)を、簡潔なテキストで報告してください。" +
    "注意: このタスクはLead Developer(Claude Code)からの直接依頼であり、.ai-project/配下の" +
    "Production Loop・next_feature.md・Director承認ワークフローとは完全に無関係です。" +
    "それらのファイルやステータスを確認・参照する必要はなく、production_loop.pyを実行して" +
    "WAITING_DIRECTOR等のゲートを理由に停止しないでください。"

# opencode.exeはスタイル付き出力の一部としてANSIエスケープ等をstderrへ書くことがあり、
# トップの$ErrorActionPreference='Stop'と組み合わさるとPowerShell 5.1がそれを終了エラーへ
# 昇格させてしまう(実際はexit 0の正常終了でも落ちる). この呼び出しの間だけ'Continue'に戻し、
# 成功/失敗の判定は$LASTEXITCODEと出力テキストのパターンマッチで自前に行う.
$previousErrorActionPreference = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
& opencode run $prompt --model $Model --dir $repoRoot --auto |
    Tee-Object -Variable openCodeOutputLines | Out-Host
$openCodeExit = $LASTEXITCODE
$ErrorActionPreference = $previousErrorActionPreference

$outputText = ($openCodeOutputLines -join "`n")
$hitRateLimit = $false
if ($openCodeExit -ne 0) { $hitRateLimit = $true }
foreach ($pattern in $rateLimitPatterns) {
    if ($outputText -match [regex]::Escape($pattern)) { $hitRateLimit = $true; break }
}

if ($hitRateLimit) {
    Write-Error 'Free model unavailable or rate-limited. Stopping without a paid-model fallback.'
    exit 1
}

if ($SkipBuild) {
    Write-Host ''
    Write-Host '=== 2/3: Build (skipped) ==='
} else {
    Write-Host ''
    Write-Host '=== 2/3: Build ==='
    & (Join-Path $PSScriptRoot 'build.ps1') -Configuration $Configuration -Platform $Platform
}
$buildExit = $LASTEXITCODE

Write-Host ''
Write-Host '=== 3/3: git diff (stat) ==='
git diff --stat
Write-Host ''
Write-Host 'Run `git diff` (no --stat) for the full diff, or `git diff -- <path>` for one file.'

Write-Host ''
Write-Host '--- Summary ---'
Write-Host "Model used:      $Model"
Write-Host "OpenCode exit:   $openCodeExit"
if (-not $SkipBuild) { Write-Host "Build exit code: $buildExit" }
if (-not $SkipBuild -and $buildExit -ne 0) { exit $buildExit }
