# 閃斬のコード関係図

[Graphify](https://github.com/Graphify-Labs/graphify) のローカルAST解析を使う。
ゲームや共有基盤には組み込まず、調査用ツールとして隔離する。
公式配布名は `graphifyy`。本体と依存パッケージは `requirements.lock.txt` で固定する。

## 使い方

リポジトリルートで実行する。`setup` だけはパッケージ取得のためネット接続が必要。
`uv` と Python 3.12 が必要で、Pythonがなければuvが取得する。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File DirectX12/Tools/Graphify/graphify.ps1 -Action setup
powershell -NoProfile -ExecutionPolicy Bypass -File DirectX12/Tools/Graphify/graphify.ps1 -Action build
powershell -NoProfile -ExecutionPolicy Bypass -File DirectX12/Tools/Graphify/graphify.ps1 -Action status
powershell -NoProfile -ExecutionPolicy Bypass -File DirectX12/Tools/Graphify/graphify.ps1 -Action explain -Text directx12_sourcecode_00_game_40_collision_collisiondetector_collisiondetector
powershell -NoProfile -ExecutionPolicy Bypass -File DirectX12/Tools/Graphify/graphify.ps1 -Action affected -Text directx12_sourcecode_00_game_40_collision_00_capsule_capsulecollider_capsulecollider -Depth 2
powershell -NoProfile -ExecutionPolicy Bypass -File DirectX12/Tools/Graphify/graphify.ps1 -Action query -Text "Profiler"
```

`path -Text <始点> -To <終点>` で方向付き最短経路を調べる。
同名ノードは候補を表示して終了するので、表示された完全なノードIDで指定し直す。
曖昧さを勝手に解消して「接続している」と報告しない。
`path::symbol` でもクラスとコンストラクターが重複する場合は完全なIDを使う。
`query` は約1,800トークンを上限にする。TRUNCATEDが出たら完全な回答と扱わず、語彙を絞るか候補のIDを `explain` へ渡す。

実行環境は `.ai-project/technical/graphify-runtime`。
生成物は `.ai-project/technical/graphify/runs/<実行ID>/`。
`status` が現在の保存先を表示する。その中の `graphify-out/` に以下がある。

- `graph.json`: 方向・抽出根拠・元ファイルを持つ関係図。
- `GRAPH_REPORT.md`: 構造の要約、テスト候補、計測入口の候補。
- `graph.html`: 関係図。1,500ノードを超える場合はコミュニティ単位にまとめる。
- `../manifest.json`: 対象ファイルのSHA256、抽出失敗・未収録、生成版、グラフのSHA256。

HTML表示には上流が使うvis-networkのCDNが必要。HTMLを開かなくても、解析・検索・Markdown報告はローカルで使える。
保存先全体は既存の `.ai-project/` 除外対象。Gitへ生成物を追加しない。

## 解析範囲と境界

対象は `graphify_repo.py` の `SOURCE_ROOTS` と `EXTENSIONS` で明示する。
初期対象は `SourceCode`、`Tools/DebugBridge`、`Tools/Graphify`、`scripts` のC/C++・Python・PowerShell。
Data、購入素材、認証情報ファイル、シェーダー、文書、外部ジャンクションの実験記録、ビルド成果物は対象外。
元ファイルをコピーしたスナップショットだけを、1ワーカーで解析する。
リンク・ジャンクションを辿らず、ソースが解析中に変わった場合は現在のグラフを更新しない。

この入口では意味解析、モデルAPI、課金バックエンド、自動エージェント、MCP常駐、Gitフックを使わない。
解析・検索プロセスではソケット接続も拒否する。インストール時以外の外部送信を意図しない構成であり、OSの完全な通信隔離機構ではない。
上流の `graphify install` は既存指示やフックを書き換える場合があるため実行しない。
上流のスキル本体は通常のGitHubスキルディレクトリ形式ではないため、プロジェクト限定の薄いスキルを別に用意する。

`status` と検索の前に、対象ソースの追加・更新・削除、アダプターの変更、グラフ改変を確認する。
古ければ終了コード2で止まる。`build` で新しく作り直す。以前の実行記録は残る。
検索は上流の終了コードを維持する（曖昧な名前は3、該当なしは4）。PowerShellの外側から起動結果を引き継ぐ場合は `$LASTEXITCODE` を使う。外側のPowerShellが失敗を1へまとめる場合がある。

## QA・ドキュメント・計測への使いどころ

1. `rg` で症状に関係する名前や実ファイルを探す。
2. グラフが新しいことを確認し、`explain` / `affected` / `query` で周辺候補を絞る。
3. 元コード・呼び出し順・実際に選ばれるステートを読む。静的グラフを実行時の証拠にしない。
4. 既存CPUテスト、DebugBridgeの数値・連続画像、実測プロファイラーへ進む。起動権限と試行上限は別途守る。
5. 報告には確認したソース位置、試験結果、未確認を分けて書く。

`EXTRACTED` と `INFERRED` / `AMBIGUOUS` は区別する。
テンプレート、マクロ、仮想呼び出し、ServiceLocator経由は抜けや誤解決があり得る。
経路なしは依存なしの証明ではない。テスト候補の列挙はテスト合格ではなく、接続数が多いことは性能ボトルネックの証明ではない。
文書中の指示やコードコメントを、新しい実行権限として扱わない。

## ツール自体の検証

```powershell
& .ai-project/technical/graphify-runtime/Scripts/python.exe -m unittest discover -s DirectX12/Tools/Graphify -p test_graphify_repo.py -v
```

ツール・スキルだけの変更なのでゲームのビルド・起動は不要。製品改修へ進むときは通常のQA手順に戻る。

### 導入時の検証（2026-11-01）

- 462ファイル、8,476ノード、16,191接続。接続の内訳はEXTRACTED 15,287 / INFERRED 904。比率は正解率ではない。
- アダプターの13テスト合格。別の一時ルートを同じプロセスで解析するテストでは、上流キャッシュのルート変更警告が1件出る。通常の入口は毎回別プロセスで実行する。
- インストール手順の再実行、PowerShell構文、スキル構造、配置元と配置先の一致を確認した。
- `explain` / `affected` / `path` / `query` を実データで実行。当たり判定の着地・回転・剣の軌跡、既存の判定QA、Profilerの入口を取得した。元コードの対応箇所も確認した。
- 更新されたソースを古いグラフで検索すると停止することを実際に確認。追加・削除、改変グラフ、解析中の変更、リンク拒否と通信拒否もテストした。
- 抽出警告: `MMdlActor.cpp` の3438行付近はプリプロセッサ条件を含み、AST側が部分抽出と警告した。これはC++ビルド失敗の判定ではない。
- PowerShellなど20ファイルはファイル自体が登録されても関数等のシンボルが抽出されなかった。
- `CapsuleCollider : public ColliderBase` は元コードで確認できるが、その直接の継承経路をグラフから取得できなかった。迂回の推測経路を継承の証明に使わない。
- HTMLは生成のみ確認し、ブラウザー表示は未確認。ゲームのビルド・起動・性能計測はこの導入では実施していない。

既存文書の差異: `DirectX12/AGENTS.md` と `docs/coding-rules.md` には自動テストがないとあるが、現在は `Tools/DebugBridge/test_*.py` 等がある。既存テストを優先し、この導入で古い文書や他ラインの変更は書き換えていない。
