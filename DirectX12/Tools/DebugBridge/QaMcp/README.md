# 閃斬QA ローカルMCP試作

保存済みの固定ステップQAを参照し、保存された入力列を検証するWindows用stdioサーバー。Python 3.12と[公式MCP Python SDK 1.30.0](https://github.com/modelcontextprotocol/python-sdk/tree/v1.30.0)（MIT）を使う。固定ステップの形式は、同じworktreeの `RunFixedStepQa.ps1 -ValidateOnly` に委ねる。アダプターは分析結果を再計算せず、既存の `summary.json` と `qa_report.json` を読み出す。

## 起動準備

試作フォルダーを基準に、PowerShellで実行する。検証済みのローカル仮想環境がある場合は、そのPythonを指定できる。

```powershell
py -3.12 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe -B test_stdio.py
```

`--evidence-root` は `fixed_step_qa_<32桁の小文字16進ID>` が直下に並ぶフォルダー。複数を設定する場合はオプションを繰り返す。ルートは指定順に `root-1`、`root-2` となる。

## ツールと入力

| ツール | 入力 | 出力 |
|---|---|---|
| `qa.get_capabilities` | なし | ルートの絶対パスと利用可否、対応機能、サイズ上限 |
| `qa.list_runs` | 任意の `root_id`、`offset`（既定0）、`limit`（既定25、最大100） | run ID、作成日時、要約状態、次ページ |
| `qa.get_run_report` | `run_id`、任意の `root_id`、`image_offset`（既定0）、`image_limit`（既定100、最大200） | 保存された二つの要約、分析状態、人による視覚確認の要否、runからの相対証拠パスとサイズ |
| `qa.validate_case` | `run_id`、任意の `root_id`、`capture`（既定false）、`collision_review`（既定false）、`view_mode`（既定 `default`） | run内の `sequence.json` に対する既存ランナーの形式判定 |

同じIDが複数ルートに存在する場合は `root_id` を付ける。視点は `default`、`clean`、`side`、`reverse-close`、`feet-oblique`。画像は `game/0000.png` のような相対パスとサイズを返す。開くには能力一覧のルート、応答の `directory`、画像の `path` を順に結ぶ。既存レポート本文に保存当時のパスが含まれる場合は、その値を保存記録として返す。

検証成功の応答例は次の形になる（ハッシュ等は省略）。

```json
{"status":"ok","validation":{"valid":true,"steps":160,"hz":60,"gameLaunched":false}}
```

記録欠損の例。

```json
{"status":"incomplete","analysis_status":"unavailable","human_visual_review":"required","issues":[{"path":"qa_report.json","reason":"missing"}]}
```

保存済みの分析状態と、人による画面確認は別欄に出る。入力IDは厳格に検査し、許可リスト以外のファイルは列挙しない。JSONは1 MiB、他の証拠ファイルは32 MiBまで。ディレクトリごとの走査上限は20,000項目。リンク、ジャンクション、複数の名前から参照されるファイルを拒否する。同時に別プロセスがパスやファイルを入れ替える環境は対象外なので、ローカルの確定済みの証拠フォルダーを設定する。

## Codexへ手動で登録する場合

次のコマンドはユーザーのグローバル設定 `~/.codex/config.toml` を更新する。変数には実際の絶対パスを指定する。[CodexのMCP設定](https://learn.chatgpt.com/docs/extend/mcp?surface=cli)

```powershell
$python = 'C:/path/to/.venv/Scripts/python.exe'
$server = 'C:/path/to/worktree/DirectX12/Tools/DebugBridge/QaMcp/server.py'
$evidence = 'C:/path/to/qa-evidence'
codex mcp add senzan-qa -- $python -B $server --evidence-root $evidence
codex mcp list
```

新しいCodexセッションで `qa.get_capabilities` を呼び、証拠ルートを確認する。設定を外すには `codex mcp remove senzan-qa` を使う。stdioのサーバーは接続元のセッションを閉じると終了する。障害の切り分けは `test_stdio.py` を端末で実行すると、SDKの診断を標準エラーで確認できる。
