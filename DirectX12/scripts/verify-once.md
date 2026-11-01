# 単発ビルド・起動確認

`DirectX12`フォルダで実行する。

```powershell
powershell -NoProfile -File scripts\verify-once.ps1
```

1. 動作中の`DirectX12`プロセスがある場合は終了コード3で停止する。
2. 既存の`build.ps1`でDebug/Release x64を順にビルドする。
3. 両方が終了コード0・エラー0・警告0の場合、Debugのゲームを起動する。
4. 8秒生存したら、そのゲームのクライアント画面だけを`startup.png`へ保存する。
5. 今回起動したゲームへ通常終了を要求し、終了コードを記録する。

`build.ps1`の集計が欠けた場合も失敗扱い。stdout/stderr中のC/MSB等の警告・エラー診断も確認する。通常終了が10秒で完了しない場合、強制終了せずPIDを記録して失敗扱いにする。

ビルドの待機対象はbuild.ps1を実行する子プロセス本体。Visual Studioのコンパイラ補助プロセスが残っていても、その終了を待ち続けない。

結果はリポジトリ直下の`.ai-project\technical\verification\<UTC日時>\`へ保存する。このフォルダは既存のGit除外範囲にある。

- `result.json`：各段階の状態、終了コード、ビルド集計、exeのSHA256、PID、画面情報。
- `build-Debug.log` / `build-Release.log`：ビルドの標準出力。
- `build-*.stderr.log`：標準エラー。
- `startup.png`：対象ゲームの起動画面。

保存先や待機時間を変える場合：

```powershell
powershell -NoProfile -File scripts\verify-once.ps1 -OutputRoot C:\Temp\SenzanVerification -StartupSeconds 10 -CloseTimeoutSeconds 10
```

| 終了コード | 意味 |
| --- | --- |
| 0 | ビルド、起動生存、画面保存、通常終了が成功 |
| 1 | 起動・画面取得・終了などの実行時失敗 |
| 2 | ビルド失敗、警告あり、または集計を確認できない |
| 3 | 既存ゲームが動作中のため競合を避けて停止 |

0は画面内容の自動判定や、アニメーションの滑らかさの保証ではない。`startup.png`を確認する人・エージェントは、実行時点の画面が正しいかを別途判断する。`result.json`の`VisualReview`はそのため`pending`となる。

Releaseはビルドのみで、今回の起動対象はDebug。常駐、インストール、権限設定変更、commit/pushは行わない。既存のソース差分はそのままビルド対象になる。
