# 閃斬のDebugBridgeフレームQA

[入口へ戻る](../../SKILL.md) / [閃斬固有の制約](senzan.md)

実行・再解析に入る前に読む。以下はリポジトリルートからの相対パス。
詳細は [AUTO_QA.md](../../../../../DirectX12/Tools/DebugBridge/AUTO_QA.md) と使用するツールの現行実装を読む。
ここには実行入口と選び方だけを置き、ツールや証拠をスキル内へコピーしない。

## 実行前

- 現在の依頼、対象WIP、ライブプロセス、残り試行枠を確認する。過去の日付付き成功記録は手順例であり、現行バイナリの保証ではない。
- 製品編集・ビルド・起動前は既存 `assert_no_active_build_20261021.ps1` を使い、失敗なら開始しない。所在は `senzan.md` を参照。
- 明示許可がない前面化・実入力・点灯はしない。既存ランナーのHidden/VirtualPadと所有プロセスの終了管理を使う。
- Pythonは利用できる実体を確認する。Storeスタブなら `py -3` 等を使う。PowerShellランナーはWindows PowerShell 5.1で動かす。
- 現行の固定stepランナーは `DirectX12/x64/Debug/DirectX12.exe` をexe親ディレクトリから起動する。手動起動のcwd指示を上書き引数で押し付けない。
- `.ai-project/technical/evidence` は外部ジャンクション。再帰走査・新規書込をせず、新規試行は実体のある `dispatch/` の一意な保存先へ置く。

## 依頼から計画・実行

`request.json` の `text` に元の文章を保存する。Codexが `plan.json` を作る。
現行例は `.ai-project/technical/dispatch/qa_stop_interrupt_request_20261031.json` と `qa_final_normal_plan_20261031.json`。
例のSHA、閾値、状態番号、ケース条件を無条件に流用しない。

planには `request_sha256`（textのUTF-8 SHA256）、`interpretation`、`question`、`stop_condition`、`not_proven`、
`source_evidence`（path/reason）、`hz`、`view_mode`、`segments`、`checks`、`visual_review` を持たせる。
入力は押下/保持/解放を表すsegments、期待値には独立した `basis` を付ける。正確な制約は `qa_request.py` を確認する。

```powershell
py -3 DirectX12/Tools/DebugBridge/qa_request.py compile <request.json> <plan.json> <新規bundle>
py -3 DirectX12/Tools/DebugBridge/qa_request.py run <bundle> <既存の出力親> --timeout 120
```

compileはゲームを起動しない。runは1回起動する。タイムアウトと試行数は今回の計画に合わせる。
manifestのSHAは依頼・計画・入力・ケースを束ねるが、依頼の条件を満たすかはCodexが別に確認する。
run前にsource_evidenceの根拠が現行でも有効か確認する。古いbundleの整合性だけでは現行コードの期待動作を保証しない。
原画像、入力、case、実バイナリSHA、時刻、画像内描画番号、実終了を確認する。準備応答と自然終了は別。

任意の `initial_conditions` は位置/yaw・ゲージ加算と、許可されたBoss行動の初回開始。`setup-v1` と `game/fixed_setup.json` の実適用を照合する。`boss_state` を指定する場合は追加能力 `bossActionSetup: state-v1` と `post_boss_state` を確認する。許可IDと制約はAUTO_QA.mdを参照する。
通常経路の回帰では不要なら省略し、fixtureで自然獲得やセーブ復元を検証したことにしない。

## 必要な評価だけ選ぶ

| 問い | 現行ツール・読む証拠 |
| --- | --- |
| 状態・移動・入力時刻 | `analyze_qa.py`、`fixed_steps.csv`、状態記録 |
| フレーム同一性・連続再生 | `visual_qa.py`、画像内 `magenta16-v1`、`visual_review.html` |
| 画像だけの足滑り | `image_foot_qa.py`。接地注釈、靴/床ROI、LK/templateを[評価基準](../checks/visual-evidence.md)に従って使う |
| 最終足姿勢の並進と回転 | `foot_pose_qa.py`。feet-obliqueの `foot-basis-v1` を画像と別の根拠にする |
| 剣と判定 | planの `collision_review: true`、`collision_qa.py`、実Game Viewを持つ `collision-v2`。両陣営の攻撃/被弾、パリィ、押し出しを区別。旧v1の重ね合わせは無効 |
| 判定の出現時刻・場所 | planの `attack_alignment`、`attack_alignment_qa.py`。通常3段の設定を固定し、実状態時計・手ボーン・カプセルを比較。HTMLで異常フレームへ移動 |
| 必殺技の構図 | `scene_framing_qa.py`、`scene-probe-v1`、実画像。球の投影だけで可視合格にしない |
| HUDの重なり | `qa_request.py review-ui`、可視性/矩形/許容ペアの注釈。追加起動不要 |
| 注目区間の一覧 | `make_review_strip.py`。必要な原寸画像も開く |

```powershell
py -3 DirectX12/Tools/DebugBridge/qa_request.py review-ui <request.json> <annotation.json> <保存済みrun> <新規出力>
py -3 DirectX12/Tools/DebugBridge/make_review_strip.py <run> <新規PNG> --start 60 --count 16
```

画像追跡依存は `image_tracking_requirements.txt` と既存QA専用環境を使い、ゲーム依存に加えない。
不足した観測を理由にGPU資源経路・スワップチェイン・素材・認証を無断で変更しない。
現行の固定stepは同期撮影であり、長時間非同期常時録画、多周回の完全状態復元、通常FPS測定の基盤ではない。

Bossには `boss-collision-probe-v1` の最終右手・各判定ID・Snowballのphase等の観測がある。通常3段の時刻検査契約とは別。縦掃引の始点が記録されていても解析器は連続接触を保証せず、移動する受け手・旧記録の情報欠落も未検証として扱う。詳細と既存の独立測定例はAUTO_QA.mdの「剣・判定・HPの照合」を参照する。

Snowballの区間掃引はtraceの `sphere_sweep` に記録する。前のサンプルから同じ半径・攻撃IDの球を移動させる指定で、武器の姿勢サンプルとは意味が異なる。`collision_qa.py` は現時点では区間内の連続接触を再構築せず `sphere_sweep_unverified` とする。実LegacySnowballと衝突検出を使うCPU試験の入口は判定台帳F009。描画と時計だけをstub化した試験を、通常戦闘や実機画像の代用にしない。

`fixed_steps.csv` の `game_dt` はMainScene更新前、`time_scale` は更新後の値。Playerの被弾処理が途中でスケールを変えると、後に更新されるBossの時計・ブレンド時間は先頭の `game_dt` と異なる。Boss固有のJustDodgeスローもあるため、後のscaleを全ケースへ機械的に掛け直さず、その試行の変更順序と実クリップ時刻で検証する。保存済みJumpOnlyの限定復元例は判定台帳F007。右手基底との一致と、画像上で確認できる範囲を分けている。

## 攻撃判定の選択

[攻撃判定の考え方](../checks/attack-alignment.md)を読んでから、現行の対象範囲と実装を確かめる。
Player通常3段の例として、planへ次を追加する。利用者にJSONを書かせずCodexが組み立てる。

```json
"collision_review": true,
"attack_alignment": {
  "path": "DirectX12/Tools/DebugBridge/attack_alignment_player.json",
  "required_states": [3, 4, 5],
  "require_all_windows": true
}
```

`qa_request.py compile` が武器参照と各ステート設定をcaseに固定する。`run` は画像と `attack-alignment-v1` 観測を記録し、自動解析する。
3/4/5は現在のPlayer通常攻撃のIDであり、別キャラクターや将来の状態構成へ無条件に流用しない。
最初から中断を試す場合だけ、対象ステートと `require_all_windows: false` の理由を計画へ残す。未到達を見た後に合格へ変更しない。

出力は `attack_alignment/attack_alignment_report.json`、`timeline.csv`、注釈PNG、コマ送り/異常frameへ移動できる `index.html`。
`qa_report.json` の全体status、個別の `attack_alignment_status`、元の数値結果、coverageを併読する。
保存済みの同じ記録を調べ直す場合は、新しい出力名で次を使い、ゲームを起動しない。

```powershell
py -3 DirectX12/Tools/DebugBridge/attack_alignment_qa.py <保存済みrun> <新規出力フォルダ>
```

旧画像だけで必要な観測を復元できるとは扱わない。見た目は原画像で別に確認する。
過去実証は `.ai-project/technical/dispatch/qa_attack_alignment_result_20261031.md`。60Hzの全8窓と、30Hzでは被弾で未到達だった窓を区別しており、次の試行の合格基準そのものではない。

## 修正・検証と引き継ぎ

変更箇所に応じたBOM/ビルド/CPUテストを行い、必要な実機比較を別に行う。
Debug/Releaseのビルド構成、warning/error件数、実行有無を分けて残す。文書だけの編集でゲームをビルド・起動しない。
判定器の検査入口は `py -3 -m unittest discover -s DirectX12/Tools/DebugBridge -p 'test_*qa.py' -q`。
依存と書込可能なTEMPを確認し、テスト件数を実機の行動網羅数にしない。

過去実証の入口は `.ai-project/technical/dispatch/qa_goal_acceptance_20261031.json` と `qa_goal_final_audit_result_20261031.json`（同じdispatch配下）。
過去の10試行/1516画像は監査した範囲であり、次の依頼の合格条件ではない。
新しいrequest/plan/bundle/resultに今回の結果を残し、完了済みゴールや共有Production Loopの別Featureを再開しない。
