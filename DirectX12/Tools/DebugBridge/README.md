# DebugBridge Tools

DebugBridge Protocol v1 (`docs/debug_bridge_protocol.md`) の共有契約テストと
C# Editorツールの雛形。ゲーム側のNamed Pipeサーバーは
`SourceCode/99_Utility/DebugBridge/` にあり、Debug構成だけで動作する。

## 構成

```
samples/                     C++とC#が共通で読むサンプルJSON(原本)
  request_handshake.json / response_handshake.json
  request_ping.json       / response_ping.json
  request_get_runtime_info.json / response_get_runtime_info.json
  response_error_unknown_command.json
  event_hp_changed.json
CSharp/
  DebugBridge.Contract/      エンベロープ検証ライブラリ(EnvelopeValidator)
  DebugBridge.ContractTests/ 上記の契約テスト(コンソール)
DebugBridgeContractTest.cpp  C++側契約テスト(nlohmann json使用)
DebugBridgeTools.sln         C#ツール用ソリューション(ゲームvcxprojから独立)
```

## 実行方法

### C++ (DirectX12ディレクトリから)
```powershell
cl /nologo /EHsc /std:c++20 /W4 /I Data\Library tools\DebugBridge\DebugBridgeContractTest.cpp
.\DebugBridgeContractTest.exe tools\DebugBridge\samples
$env:SENZAN_CONTRACT_TEST_EXE = (Resolve-Path .\DebugBridgeContractTest.exe).Path
python tools\DebugBridge\test_contract_validator.py
```

### C# (このディレクトリから)
```powershell
dotnet build DebugBridgeTools.sln
dotnet run --project CSharp\DebugBridge.ContractTests --no-build -- samples
```

どちらも `ALL PASSED` / `8 passed, 0 failed` になれば契約一致。

## 後続AIへのルール

1. Named Pipeサーバー(C++)/クライアント(C#)実装前に、必ず本テストを通すこと。
2. サンプルJSONを変更する場合は docs/debug_bridge_protocol.md のバージョンポリシー
   (フィールド追加=マイナー、破壊=メジャー)に従い、C++/C#両テストを同時に更新すること。
3. テスト失敗時は `field '<名>' — <理由>` の出力で不一致フィールドを特定できる。

## 固定ステップのゲーム画面確認

`RunFixedStepQa.bat` はDebug版を起動し、指定した入力を1stepずつVirtualPadへ渡す。stepの描画と保存が終わってから応答を受け取り、次の入力までゲーム更新を待つ。撮影・応答の待ち時間は固定stepやスロー残時間に加えず、実行期限には実時間を使う。通常のゲーム動作とReleaseにこのモードはない。

次のコマンドは実際にゲームを1回起動する。既存の試行上限がある場合は、その範囲でのみ実行する。

```powershell
cd DirectX12\Tools\DebugBridge
.\RunFixedStepQa.bat -SequencePath .\FixedStepExample.json -OutputRoot C:\path\to\existing\output -Capture -WaitAfterFirstStepSeconds 1 -TimeoutSeconds 120
```

`-Capture` を外すと画像を保存せず、同じ入力ファイルを比較に使える。`-WaitAfterFirstStepSeconds` を指定すると、最初のstepの後に実時間で待ち、前後の状態を照合する。`-ValidateOnly` は入力形式の検査だけを行い、ゲームを起動しない。出力先は既存フォルダを指定し、実行ごとに新しいフォルダを作る。起動したゲームは非表示・非アクティブで、入力はVirtualPadを使う。

入力JSONは `hz` と `steps` を持つ。各stepは `held`、`extraHeld`、2要素の `move` を指定する。ボタン番号は `0=None`、`6=Attack`、`7=Parry`、`8=Dodge`、`10=SpecialAttack`。`move` の長さは1以下、step数は1〜10000、`hz` は1〜240。例には押下・保持・解放を含む。

`summary.json` には実行ファイルと入力のSHA256、要求・完了step数、期限、終了状態を保存する。`protocol.jsonl` は要求と応答の詳細、`game/states.csv` と `game/fixed_steps.csv` は状態・入力履歴、撮影時の `game/captures.csv` とPNGは同じstep番号を使う。待機を指定した場合は `wait_observation.json` に待機前後の状態を保存する。乱数seedはDebug QAのみ0固定で、モデル準備中のstep数と開始時の状態も記録する。

撮影あり・なしの2件を取得した後は `CompareFixedStepQa.ps1 -RunA <folder> -RunB <folder>` で、対象版、入力、開始状態、stepごとの記録と画像ファイルの対応を比較できる。画像が実際の状態を描いていること、待機中の世界停止、通常プレイの操作感は別途実機確認が必要。
