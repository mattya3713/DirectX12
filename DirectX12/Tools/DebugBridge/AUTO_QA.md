# 自動QA（Debug）

2026-10-31のゴールは、Codexが依頼解釈・画面判断・原因推論・修正を担当する形で一連の流れを実証した。要求別の監査は `.ai-project/technical/dispatch/qa_goal_acceptance_20261031.json`、原証拠の再照合は `qa_goal_final_audit_result_20261031.json`。過去の各resultにあるgoal_complete:falseや未完了という記述は、その時点の記録として保全している。単体の常駐サービスや、全ゲーム品質を自動保証する検出器が完成した意味ではない。

`run_auto_qa.py` は既存の固定stepランナーを1回起動し、入力・状態・画像の記録を検査して `qa_report.json` を出力する。VirtualPadを使い、ウィンドウの前面化や実キー入力はしない。起動前の競合確認・終了処理は既存ランナーが行う。

## 自然言語の依頼から実験する入口

`qa_request.py` は、元の依頼文とCodexが組み立てた実験を結び付けて既存ランナーへ渡す。自然言語の解釈・原因推論・コード修正・画像の意味の判断は、このチャットのCodexが担当する。スクリプト単体が文章を理解して自動修正するサービスではなく、追加の有料モデル/APIも呼ばない。文章中の特定の単語から固定ケースを選ぶ処理はない。

Codexは依頼をそのまま `request.json` の `text` へ残し、調査した現行コードを根拠に `plan.json` を作る。計画には解釈、今回の問い、打ち切り条件、未検証の範囲、コード上の根拠、画面で見る項目、任意の操作列、数値の期待値とその理由を含める。依頼者が毎回このJSONを手書きする想定ではない。先にコードと過去の試行を調べ、同じ条件の無意味な再実行は避ける。

実行前後に、依頼の条件が操作列に入っているかも確認する。「保持したまま」「離した直後」「同じプロセスの3周目」などを省いた計画は、その依頼を検証できない。今回の近傍テストでは回避中に入力を離す計画不足を見つけ、原記録を保全して連続保持の別計画へ修正した。SHA一致や数値成功だけで依頼への適合を保証しない。

```powershell
py -3 DirectX12/Tools/DebugBridge/qa_request.py compile <request.json> <plan.json> <新規bundleフォルダ>
py -3 DirectX12/Tools/DebugBridge/qa_request.py run <bundleフォルダ> <既存の出力先> --timeout 120
```

`compile` は起動しない。依頼文のSHAと計画の対応、操作・期待値の範囲、根拠ファイル、観察計画を確認し、操作列とケースとSHA付きmanifestを保存する。`run` はそのbundleが変更されていないことを確認して、実際に1回だけ非干渉起動する。全フレームを撮影し、各試行に `case.json` のコピーも残す。既存bundle・試行は上書きしない。状態や見た目が不明なら次の実験をCodexが判断し、別の計画として残す。

計画例: `.ai-project/technical/dispatch/qa_dodge_request_20261031.json` と `qa_dodge_plan_20261031.json`。入力の各segmentは `frames`、任意の `held` / `extra_held`（`none` / `attack` / `parry` / `dodge` / `special`）、`move: [x,y]`。`hz` と `view_mode` も計画で選ぶ。押下・保持・解放はsegmentの並びで表現し、不要な連打や長時間実行を自動追加しない。

数値チェックは単一stepに加え、`measure: distance_xz`（PlayerのXZ変位）、`delta`（指定fieldの差分）、`min` / `max`（区間内の極値）を使える。`from_step`〜`step`の範囲で計測し、`op` / `value` と比較する。変位と移動経路長は別物なので混同しない。期待値の `basis` は現在のコードや仕様から決め、出力に合わせて緩めない。

この入口は実験の再実行まで。修正前後の画像評価、原因確定、修正のレビュー、回帰確認を省略して依頼完了にはしない。元の依頼・計画・結果が揃っていても、その依頼を解決できた証明とは別である。

## 単一の操作列を直接実行する

初期状態の再現が必要な場合、planに任意の `initial_conditions` を指定できる。`player_position` / `boss_position` は世界座標3要素、`player_yaw` / `boss_yaw` はラジアン、`charge_ult_ratio` は最大ゲージに対する加算比0〜1。値は有限で絶対値10000以下、未知のフィールドは拒否する。HP・コライダー・速度はこの入口から変更できない。

任意の `boss_state` は初回だけBoss行動を開始するfixture。現在の許可IDは3/4/5/6/7/10/11/12/13で、bool・小数・文字列や専用引数が必要な反応状態は拒否する。指定時は `qa.fixed_status.bossActionSetup: state-v1` が必須。`fixed_setup.json` の `post_boss_state` も照合する。位置等を適用してから行動へ入るため、開始方向・狙いもその配置から決まる。自然なAI抽選や通常経路での到達を検証したことにはしない。

条件は入力SHAに含め、実行前に `qa.fixed_status.initialConditions: setup-v1` を確認し、step0のpayload `initialConditions` で一度だけ渡す。2回目や不正形式は拒否する。省略した既存入力には条件変更を行わない。`game/fixed_setup.json` に依頼条件と適用後の実位置/yaw/ゲージを記録し、判定器も適用を照合する。テスト用ゲージは自然獲得やセーブ状態の完全復元とは区別する。

```powershell
py -3 DirectX12/Tools/DebugBridge/run_auto_qa.py `
  .ai-project/technical/dispatch/auto_qa_parry_sequence_20261030.json `
  .ai-project/technical/dispatch/auto_qa_parry_case_20261030.json `
  .ai-project/technical/dispatch --capture
```

指定した出力先は実行前に存在している必要がある。実行ごとの `fixed_step_qa_...` に入力コピー、プロセス結果、時刻付き状態、画像、判定を保存する。ゲームを実際に起動するため、他の作業や過去の試行上限を確認してから実行する。

数値判定は `pass` / `fail` / `inconclusive`。期待値と実測値を記録し、期待値に反した場合はフレーム番号と存在する画像を示す。入力・証拠の不整合は成功とせず `inconclusive` とする。終了コードは順に0 / 1 / 2。

`--capture` では `visual_review.html` と `visual_review.json` も作る。HTMLで記録画像を連続再生・コマ送りし、各フレームの入力、状態、判定、数値の期待値と実測値を確認できる。Pillowが利用できる場合は画面全体がほぼ黒い画像を異常候補として記録する。フェード等を含むため、候補を即バグと扱わない。Pillowがなければ画像の内容検査は未実施と表示する。見た目は常に `review_required` とし、数値の合格から見た目の合格を推定しない。

既定では全ステップを撮影する。`--capture-every-n-steps 6` で6ステップごとの撮影に切り替え、`--important-ranges-json '[{"begin":12,"end":18}]'` で指定区間の全ステップを撮影できる。区間の両端を含み、番号は0から始まる。`capture_manifest.csv` に全ステップの撮影結果を保存する。意図的に省いたステップも数値判定に使い、画像レビューでは未観測として表示する。撮影予定の画像が欠けた場合は `inconclusive` とする。衝突レビューや連続フレームを必要とする足の追跡には全撮影を使う。

既存記録を再起動せずに確認画面へ変換する場合:

```powershell
py -3 DirectX12/Tools/DebugBridge/visual_qa.py <記録フォルダ> <ケースJSON>
```

同じ記録に確認画面が存在する場合は上書きせず停止する。

## 剣・判定・HPの照合

攻撃の調査では計画に `collision_review: true` を追加できる。必要な場合だけ実コライダーの観測を有効にし、`run_auto_qa.py --capture --collision-review` / `RunFixedStepQa.ps1 -Capture -CollisionReview` に渡す。既存の計画は既定で無効。結果の `collision_status` と数値の `status` は別であり、画像評価を数値成功へ混ぜない。

観測したstepは `game/collision_geometry.jsonl` に実際の登録カプセルとサンプル軌跡、有効化ID、衝突イベント、描画済みScene CBのカメラを残す。衝突検出を再実行したりゲームの判定を広げたりしない。記録は `post_collision_post_draw`。HPは直前の衝突を次更新で消費した値であり、同じ番号でHPが減らないだけで欠落としない。

`collision-v2` は実際に提出されたImGui描画データから、シーンテクスチャの画像quadを一意に取得する。画面上の表示位置とサイズ、通常のUVを検査する。Game Viewをドックした場合、スワップチェイン全体へ投影してはいけない。quadが見つからない・複数・切れている・UVが通常と異なる場合は記録を中断し、推測した表示位置で続けない。ポストプロセスでの座標歪曲や他UIによる遮蔽をこの矩形だけで解決したとはしない。

`collision_qa.py <記録フォルダ> <新規出力フォルダ>` は同じ記録の画素マーカー・フレーム・時刻・run IDを検査し、原画像を変更せず重ね合わせ画像を作る。通常の自動入口では各試行の `collision_review/` に自動生成する。赤は現在姿勢の攻撃線分と半径、橙は有効サンプルと明示した縦掃引の始点、水色は被弾、緑はパリィ、紫は押し出し、灰色は身体カプセル、白い点は検出された接触点。深度に関係なく重ねる観測用の図で、ゲーム自体が描画したコライダーではない。

独立した線分間距離を用い、静止している被弾カプセルと各有効サンプルの重なりを照合する。重なりがあるのに対応する有効化IDのイベントが無ければ `candidate`。これだけでゲームの不具合確定にはしない。動く被弾側、サンプル間の連続接触、ダメージ受理の因果関係は別検証。次更新のHP変化は時間上の対応として記録し、左右の剣・複数更新を同じsource/有効化IDでまとめる。正常合格は返さず、問題候補が無くても `review_required`。

照合対象は相互maskが許可するPlayerAttack→EnemyDamage、EnemyAttack→PlayerDamage/PlayerParry、BossPush→PlayerBody。防御と押し出しへHP減少を要求しない。`vertical_sweep` / `sweep_begin` を持つ記録でも縦掃引の連続接触は再構築しておらず、`vertical_sweep_unverified` とする。旧Boss記録に掃引情報がなければ `source_sweep_unrecorded`。移動する受け手の過去姿勢も記録後には更新済みの場合があるため、終点の非接触だけで検出漏れと断定しない。

任意の `boss_probe: boss-collision-probe-v1` はBossのstate/clip時刻・位置/向き/倍率、最終右手基底、剣/レーザー/咆哮/落下のID、各Snowballのphase/位置/発射点/目標/scaleを記録する。通常3段の `attack-alignment-v1` と別の観測で、Boss全行動の自動時刻合否契約ではない。手動制御クリップではplayback_speed=0でもclip_secondsが進む。時刻を倍率だけから推定しない。

投擲の独立形状測定と前後比較の入口は `.ai-project/technical/dispatch/collider_alignment_inventory_20261031.md` のF003。実メッシュと原点を測った結果と、既存の衝突形状を分けて比較している。球の外形一致は、飛翔中のすり抜け・全パリィ境界・全攻撃の検証を意味しない。

Snowballの区間掃引は各traceサンプルの任意bool `sphere_sweep` に記録する。trueは直前の同一半径・同一有効化IDの球から、そのframe fractionまでの連続移動を示す。通常の武器姿勢サンプルとは別。解析器は形式を検査するが連続接触は未再構築のため `sphere_sweep_unverified` とし、点サンプルの非接触をすり抜けや正常の根拠にしない。製品の投擲クラスとCollisionDetectorを使ったCPU回帰は台帳F009にあり、実機の画面確認とは区別する。

最初の `collision-v1` はGame Viewの表示矩形を欠き、重ね合わせがずれた。`qa_collision_near_review_20261031/INVALID_MAPPING.md` に失敗を保存し、現行ツールは旧形式を拒否する。v2の実機例は `fixed_step_qa_616d6131bb2745788f90a5bab6321adc/`。単発初段は52番の衝突→53番のBoss HP -25を記録し、49/52/58番で剣と線分の対応をCodexが確認した。全攻撃・通常FPS・足滑りの解決を示すものではない。

## 攻撃の出現時刻・場所をステート基準で検査する

Player通常3段には `attack_alignment_qa.py` を使う。planで `collision_review: true` と次の選択を指定する。

```json
"attack_alignment": {
  "path": "DirectX12/Tools/DebugBridge/attack_alignment_player.json",
  "required_states": [3, 4, 5],
  "require_all_windows": true
}
```

compile時に各ステートの設定JSON、クリップ、倍率、判定区間、手ボーン空間の武器中心線・半径をcaseへ固定し、元ファイルのSHAも残す。現行の通常3段を対象とした契約であり、別モデルや武器へそのまま流用しない。窓や武器の設計を変えた場合は根拠を確認して契約を改訂し、新しいbundleを作る。結果へ合わせて許容誤差を広げない。

ゲームはDebugのcollision観測時だけ、実Combatの前回/今回時刻、読み込んだ窓と有効化ID、実際の再生クリップ/時刻、最終手ボーンの基底と左右の実コライダーIDを `attack-alignment-v1` として記録する。これらは読み取り用であり、攻撃設定・当たり判定・再生速度を書き換えない。

検査は次を分離する。

- 状態秒で更新区間が有効窓を通過したかと、実際のON/OFF。3段目の1ms窓も終点だけで判定しない。
- 剣の独立した手ローカル参照を最終ボーン基底で変換した位置/半径と、実カプセル。
- 掃引サンプルの有効時刻、窓ごとのID、窓の抜け、更新終点の姿勢。
- 設定クリップ、実クリップ、状態時計から換算したアニメーション時刻。
- Idle/Run/回避などへ移った後の攻撃判定残留。

通常のrun入口が `attack_alignment/` に全フレームの注釈画像、`timeline.csv`、`attack_alignment_report.json`、`index.html` を生成する。HTMLはコマ送りと `Next finding` で該当フレームへ移動できる。緑は手ボーンからの武器参照、赤は有効な実判定、橙は更新中の掃引。原画像へのリンクも残し、原画像は加工しない。

保存済み記録を再解析する場合は起動不要。

```powershell
py -3 DirectX12/Tools/DebugBridge/attack_alignment_qa.py <run> <新規出力フォルダ>
```

旧記録で観測が欠ける場合や、設定が固定契約と違う場合は正常にしない。必須のステート/窓へ未到達、非対応ステートへ入った場合も `inconclusive`。意図的な途中中断のケースだけ `require_all_windows: false` を理由付きで選ぶ。

ここでのpassは契約と実装の一致。設定した有効窓自体が見た目に適切かは、前後の原画像をCodexが確認する。全スキニング頂点、掃引の中間姿勢すべて、Boss/必殺技、実時間性能は保証しない。`visual_status` は常に `review_required` とする。

実証と限界は `.ai-project/technical/dispatch/qa_attack_alignment_result_20261031.md`。60Hzの220画像で通常3段8窓を照合し、判定契約はpass。30Hzの150画像では回避中断を確認したが、再攻撃3段目が被弾で止まり5窓が未到達となったためinconclusiveを維持した。両試行の旧数値計画には「最大state番号=5」を到達条件にする誤りがあり、被弾のstate8でfail。攻撃の訪問判定には番号の最大値でなく契約のcoverageを使う。原計画・失敗結果は変えていない。

初回は攻撃前の左手コライダーがグループで除外され、次の解析ではその未設定マスク `_Max` を拒否した。記録に両手を必ず含め、非攻撃中の初期値を認めるよう修正した。通常攻撃中や有効なコライダーにはPlayerAttackを引き続き要求する。修正済み解析器で元データを再処理した結果は各試行の `attack_alignment_verified/`。ゲーム再起動や原データの補完はしていない。

## 画像だけの足追跡（実験中）

`image_foot_qa.py <記録フォルダ> <画像注釈JSON> <新規出力フォルダ> --packages <隔離パッケージフォルダ> --method lk` は靴の特徴点と静止した床を画像から追跡する。`--method template` で靴の画像パッチ照合と比較できる。ボーン座標・状態CSVは読まない。床の特徴点から平面変換を推定し、カメラ移動を差し引いた画素移動を記録する。追跡点を描いた画像はコピーとして出力し、原画像と既存出力は上書きしない。

追加ライブラリは `image_tracking_requirements.txt` に固定した。ゲーム依存には加えず、QA用Pythonの仮想環境か `pip install --target <QA専用フォルダ> -r <requirements>` で隔離する。今回の環境では `.ai-project/technical/qa-runtime/image_tracking` にOpenCV 4.13.0.92 / NumPy 2.2.6を配置し、既存のPillow 12.3.0と併用した。モデル・画像の外部送信やGPU推論はしない。

画像注釈は `.ai-project/technical/dispatch/qa_image_contact_idle_20261031.json` を参照。入力のSHA、開始画像のSHA、画像サイズ、開始・終了番号、靴ROI、床ROI、画像から見た接地の根拠、探索用の画素閾値を持つ。ROIは画像座標 `[x,y,width,height]`。靴と床のROIは重ねず、床は全区間で人物・HUDに隠れない範囲を選ぶ。画像内フレームマーカーが検証できない記録は拒否する。

`supported` はCodex/人が連続画像で接地候補を確認したという注釈で、検出器が自動で接地を証明した意味ではない。`unknown` / `swing` の区間は滑りと断定しない。候補閾値は未校正であり、`below_candidate_threshold` もゲームの正常合格ではない。追跡点の消失、床変換の不成立、画像不整合は `inconclusive`。靴の回転、接地解除、影、繰り返し模様、床と異なる奥行きは追加確認が必要。

`make_image_foot_control.py` は保存画像から、靴の矩形パッチの移動・カメラ移動・靴の消失を人工的に作る。出力は明示的な `synthetic_image_fixture` であり、ゲームの再実行や実際の足滑り修正の証拠には使わない。画像追跡器の対照実験に限定する。

2026-10-31の初期実験では、静止区間70〜79は両方式とも追跡でき、停止切り替え62〜67は両方式とも途中で追跡を失った。加工した対照画像では、カメラだけの移動、床に対する10px移動、靴の消失を区別できた。この初期撮影だけでは停止切り替えの滑りを確定できなかった。後続の斜め視点で確認・修正した停止後Idleのクリープとは、観測区間を区別する。

## 描画番号・撮影条件と終了

`--view-mode feet-oblique` は足元観測用。ThirdカメラをYaw45度・距離2.8・注視高0.45・pitch0.25にし、左右の靴が重なりにくい斜め視点で拡大する。カメラ相対 `[0.70710677,-0.70710677]` は世界-Z方向への移動になる。通常カメラや移動速度は変更しない。入力を離した瞬間と、踏み替えが終わった後を分けて見る。

この視点で `collision_review: true` を使うと、`collision_geometry.jsonl` に任意の `foot_basis_schema: foot-basis-v1` / `foot_bases` が付く。足首ボーンのローカル原点と単位XYZの4点を補正後の最終行列で評価し、同じフレームの爪先も保存する。画像だけの追跡とは別の内部情報であり、足首を接地センサーにはしない。

`foot_pose_qa.py <記録フォルダ> <新規JSON> --start 135 --end 159` で足首の平行移動と3D回転・scale、爪先移動を分けて測れる。画像番号・時刻・run IDも検査し、元の画像と出力を上書きしない。靴底の変形・荷重接地・滑りの正常/異常は自動で断定しない。

`image_foot_qa.py` のLK出力にも靴の像の回転角・scale・当てはめ誤差を追加した。テンプレート方式は並進だけを仮定するので、回転値は未計測。像の5px移動をそのまま足滑りと解釈せず、靴の回転・床のROI・遮蔽を確認する。斜め視点では画像のY移動が離地とは限らないが、既存の縦2px境界を緩めて成功にはしない。

2026-10-31のRun停止例では、画像135〜159のLK約4.576px/テンプレート5pxと、実際の足首並進を確認した。停止補正の終了後にIdleクリップの小さな足移動が通るため、MmdlActorへ接地時の水平保持を追加。既存の踏み替えが終わった後、実際の靴底頂点が平地にある足だけを対象に、高さと向きを保ったままXZを保持する。別クリップ・移動・離地・届かない目標などでは解除/rollbackする。速度変更、判定拡大、毎フレームallocation、GPU操作の追加はしていない。

同じ入力の修正前 `fixed_step_qa_9ead45f860d24527a8692f30c117577a` / 修正後 `fixed_step_qa_b0caa437701c41f6aabc768ad3a15d09` で、同じROI・同じ閾値の移動はLK0.665px、テンプレート0pxへ減少。140〜159の両足首XZ変位は1.52〜1.76e-2単位から2e-5単位未満へ減った。正常閾値の校正や全停止位相の合格ではなく、この1ケースの改善。通常カメラの再移動→回避→反撃 `fixed_step_qa_41bc85605d8148a6be082f0463bd2255` も238stepで確認した。

起動直後のIdle再生位相は試行間で異なる場合がある。今回の前後比較では0/1番のclip_timeだけが異なり、Runへ入る2番以降の状態・位置・クリップ時間は一致した。初期ポーズの画素一致まで再現できたとはしない。比較の開始条件と対象区間を明示し、初期位相が重要な別の依頼では不一致を無視しない。

2026-10-31以降の撮影では、画像右上に描画stepの16bitマーカーを描く。`frameMarker: magenta16-v1` の記録では画素から番号を復号し、全画像が記録番号と一致した場合だけ `rendered_frame_identity: verified` とする。古い画像は `unverified`、番号違いや欠落は `inconclusive`。この検査は、足の接地やコライダーと剣の一致までは保証しない。

`--view-mode side` は開始stepから距離6の横向きThirdカメラと参照床グリッドを使う。入力はカメラ相対のままなので、横切る走りを見る場合はmoveのX軸を使う。参照線は深度テストなしのデバッグ線で、キャラクターの上にも見える。実地形の接触判定として扱わない。`reverse-close` は反対側、距離8.5。

終了時は `deferExit` 付き準備要求の応答を受信した後、実際の終了要求を送る。`quitAcknowledged` はこの準備応答、`processNaturalExit` / `processExitCode` は実終了を表す。

`make_review_strip.py <記録フォルダ> <新規PNG> --start 60 --count 16 --crop 610 330 300 200` で足元などを切り出した番号付き一覧を作れる。原画像は保ち、既存出力へ上書きしない。

ケースは入力JSONのSHA256と明示的な期待値を持ち、別の入力に使うと実行前に拒否する。期待値は仕様や実装の根拠を確認して設定し、実行結果をそのまま正解にしない。現在の2ケースは `dispatch/auto_qa_first_*_20261030.json` と `dispatch/auto_qa_parry_*_20261030.json`。状態番号の根拠は `PlayerStateID.h`、攻撃・パリィから回避への遷移はそれぞれ `Combat.cpp` と `Parry.cpp`。

この判定が保証するのは定義した短いDebug仮想入力と記録上の状態だけ。画像と状態の厳密な同期、アニメーションの見栄え、実コントローラ、音、Release、通常FPS、ボス攻撃へのパリィ成功は別途確認する。キャプチャ付き固定stepで表示されたFPSを通常の性能とみなさない。

判定器自身の検査:

```powershell
py -3 -m unittest discover -s DirectX12/Tools/DebugBridge -p test_*qa.py -v
```

## 証拠の再監査（2026-10-31）

`.ai-project/technical/dispatch/qa_goal_evidence_audit_result_20261031.json` は8試行・918画像を保存済み証拠から再検査した結果。数値・番号・時刻と、攻撃幾何/画像のSHAを再確認した。918画像すべての姿勢を人間並みに合格判定した意味ではない。過去版の試行と、現行Debugの足修正後/通常カメラ回帰/空振りの3試行を区別している。足の前後比較は0/1番のIdle clip_timeだけが異なり、対象はRunへ入った2番以降。

`.ai-project/technical/dispatch/qa_sword_far_result_20261031.json` は現行Debugの実空振り対照。接近なし80stepを1回。有効窓19〜24の12組の最小隙間0.676u、イベント0、HP変化0。19/20/23/24画像でも隙間を確認し、HP不変だけで正常としなかった。Boss上半身は構図で切れており、全身の品質は未検証。

`.ai-project/technical/dispatch/qa_tracker_benchmark_result_20261031.json` は実画像25枚を各方式3回オフライン処理した比較。修正前/後の中央値はLK1.092/1.048秒、テンプレート0.956/0.967秒。初回importと注釈PNG出力は除き、証拠検査・読込・復号は含む。ゲームFPSへの換算はしない。人工対照のカメラのみ/10px移動/消失は両方式とも区別したが、精度の母集団評価ではない。

LKは回転/scaleも見る主な観測、テンプレートは並進前提の対照として併用する。この小標本では後者が少し速いが、回転や足の交差には弱い。両方ともOpenCV/NumPy/Pillowをローカルで使用し、追加サービス料金0円・追加外部API呼出0。Codexの既存利用料、電力、機器、開発時間はこの0円に含めない。

残る限界は、手動の足ROI/接地候補注釈、未校正の画素閾値、床平面の仮定、足の回転・影・遮蔽・低解像度・モーションブラー、動く被弾側の連続接触、起動直後のIdle位相。観測できない場合は別視点・別区間へ進み、判定不能を正常に変えない。Releaseはビルドのみ、通常速度での体感・性能や実コントローラは未検証。

足滑り・回避・攻撃判定の代表ケースは修正/同条件比較または不具合未再現の判断まで実証した。未知の言い回しはCodex作成の再移動→回避→反撃を238stepで試したが、独立した人間の汎化評価ではない。HUD重なりや必殺技中の遮蔽は今回の一連の実証対象外であり、自動解決済みとしない。目標全体の達成判断は別途、要求別の証拠と対応範囲から行う。

長時間・多数周回を記録する非同期の常時録画は調査済みだが未実装。現行の固定step画像保存はGPU待ちと同期PNG保存を行うため、常時録画の性能を示さない。

## 必殺技の構図と遮蔽候補

`fixed_steps.csv` の追加列 `finisher_playing` / `finisher_completed` / `finisher_builtin` / `finisher_reaction_stage` は実MainSceneの状態を記録する。衝突観測を有効にすると、collision-v2の任意 `scene`（`schema: scene-probe-v1`）に同じ位相とPlayerの構図用球を記録する。球は実際のスキニング済みメッシュの境界でも、可視性/深度遮蔽の検査でもない。

`scene_framing_qa.py <run> <新規JSON>` は記録位相・画像マーカー・時刻を照合し、Game Viewへ投影した球中心と6方向の点から範囲外候補・端候補・余白の小さいフレームを抽出する。球が収まっていてもVFXやBoss、残像、HUDで見えない可能性があるため、常に `review_required`。6点は球の投影境界全体を保証せず、実メッシュの見切れを見逃す場合もある。

`.ai-project/technical/dispatch/qa_finisher_visibility_result_20261031.json` が1回360stepの実証。Player位置(0,0,2.5)、Boss(0,0,4.5)、満ゲージ加算を明示してからSpecial入力を送り、3〜227で実Playing、228でCompleted、最終BossHP/Ultとも0。数値7項目・360画像番号・終了準備応答・自然終了0を確認した。

Codexはネイティブ画像24/60/75/83/90と開始〜結果の一覧を確認。観測した場面では主人公を識別でき、カメラ外への消失は確定しなかったが、高速斬撃中は強いVFXと多数の残像で本体を追いづらい。全中間フレームの視覚合格にはしない。HP/Ultの非表示は `DrawCombatHud()` の意図した位相分岐、完了後の白い結果画面も演出途中の消失と区別した。根拠なしにカメラ/VFXを変更していない。

浮動CutSceneデバッグ窓と左Profilerの重なりは別の観測。これを戦闘HUD同士の重なりに読み替えない。この必殺技ラウンドの時点ではHUDの個別対照は未完了で、後続のHUD節で検証した。追加時のQAテスト92件成功（重複収集含む）、Debug/Release各0warning/0error。Releaseは実行していない。

## HUDの重なりを保存済み画像で確認する

Codexが依頼と画面を確認し、可視要素の矩形、意図した非表示、観測不足、重ねてよいペアの理由を注釈する。機械がUIや日本語を自動認識した意味ではない。`qa_request.py review-ui` は新しい起動なしで元試行の入力・画像番号・時刻を検査し、注釈した矩形の交差を抽出する。

```powershell
py -3 DirectX12/Tools/DebugBridge/qa_request.py review-ui <request.json> <annotation.json> <runフォルダ> <新規出力フォルダ>
```

注釈例は `.ai-project/technical/dispatch/qa_hud_annotation_20261031.json`。依頼文SHA、試行ID、入力SHA、画像サイズと各画像SHAを持つ。要素のdomainはgame_hud/debug_ui/result_ui、visibilityはvisible/hidden_by_design/unknown。visibleは `[x,y,width,height]` が必要。`allowed_overlaps` には2要素のIDと許可理由を明記する。unknownがあれば正常ではなくinconclusive、想定外の交差はcandidate、候補なしでもreview_required。終了コード0は分析完了であり、視覚合格ではない。

出力は依頼/注釈のコピー、`ui_report.json`、矩形を重ねた画像コピー。元画像は変えず、既存出力は上書きしない。数値のpassとUI結果は別。矩形は透明部分も含むため、交差だけで文字が読めないとは確定しない。未注釈要素、文字コントラスト、実グリフ、背景VFX、別解像度も自動合格にはしない。

`qa_hud_result_20261031.json` は同じ必殺技試行の0/60/270番を再利用した実証。ゲージ3組とEND文字/背景の重ねは意図した表示。観測した戦闘HUD/結果UIに想定外交差はなく、60番のCutSceneデバッグ窓とProfilerのFPS行の交差1836pxは別のdebug_ui候補として実画像でも確認した。ゲームHUDの配置をこのために変えていない。

コピー上でCOMBOをBossゲージ/名前へ移した異常対照は5交差を検出し、画像でも覆っていることを確認。観測を意図的に保留した対照はinconclusiveを維持した。どちらもsynthetic_image_fixtureと明記し、ゲーム不具合やゲームの修正前後証拠には使わない。3評価が今回の上限で、追加起動なし。追加11テストを含む計103テスト成功（継承による重複収集あり）。

## 最終監査と次の依頼の受け方

利用者はこのチャットへ症状を文章で依頼する。Codexが本書と現行コード/証拠から問い・再現条件・期待結果を作る。依頼者にJSONや固定ケース名を選ばせる運用ではない。新しい症状を無条件に直せるという意味ではなく、再現せず/観測不足ならその根拠と次の切り分けを報告する。

1. 新規の再現操作が必要なら、元の文章をrequest、根拠と操作列をplanに残し、`qa_request.py compile` で新しいbundleを作る。既存WIP・ライブプロセス・試行上限を確認する。
2. 許可範囲の `qa_request.py run` でHidden/VirtualPadを1回実行する。数値のstatus、実終了、画像番号と時刻を別々に確認する。
3. 依頼に応じて画像追跡/最終足基底/衝突/構図/UIのレビューを選ぶ。保存済みHUDなら `review-ui` を使い、再起動しない。画像の意味・接地・可視性・意図したレイアウトはCodexが判断する。
4. 原因が確定した範囲だけ修正し、元の入力SHAと対象区間を揃えた前後比較、その変更の影響を受ける近傍条件を確認する。原画像・原試行・既存出力は保全する。

| 完成条件 | 証拠と判断 |
| --- | --- |
| 自然言語から再現と確認を構成 | dodge/stop/sword/finisherのrequest/plan/bundleとHUDのrequest/annotation。解釈はCodex、キーワード分類器なし |
| 同一試行の入力・画像・必要な状態 | 10試行1516画像を再照合。入力SHA、入力行、状態/撮影時刻、画素マーカー、実カメラ投影を区別して確認 |
| 数値と見た目を別々に報告 | numeric passとreview_required/candidate/inconclusiveを分離。足の画像追跡と内部基底、攻撃の幾何と画像も別の証拠 |
| 異常/正常/観測不足 | 実Idleクリープ、カメラのみ移動、実空振り、人工靴/UI移動、靴消失、UI観測保留。人工データをゲーム不具合にしない |
| 原因・修正・同入力比較・近傍確認 | Idle足クリープと回避開始ブレンドの2修正。前後の入力/対象区間と通常カメラの再移動/回避/反撃を確認 |
| 異なる依頼と通常経路 | 足滑り/回避/攻撃/必殺技/HUDの代表例。最終版の初期条件なし238stepも10数値項目、全画像番号、終了0 |
| 未知の言い回しを試す | 再移動→横回避→斬り返しのCodex作成文から任意の238stepを構成。独立した人間の成功率評価ではない |
| 入口・限界・証拠の引き継ぎ | 本書とrequest/plan/bundle/result、要求別acceptance、最終audit/test log。自動で判断できない箇所を明示 |

最終通常回帰は `qa_final_normal_result_20261031.json`。現行Debug SHA3A466E7F…29BBA7で238step、initialConditionsApplied=false、fixed_setup.jsonなし、初期Ult0、通常のRun→停止→Run→Dodge→Attackを確認した。以前の通常試行とは0/1番のIdle clip_timeだけが異なり、2〜237番のstate CSV全列は一致。画像160/177/197と148〜163、170〜181、194〜205の連続切り出しを確認し、見える範囲で足の引き残し/大きな伸び/武器の反転なし。全中間姿勢・体感の合格にはしない。

最終監査は、旧8試行918画像に実必殺技360と現行通常回帰238を加えた10試行1516画像が対象。全ゴール中に行った試行総数ではない。保存済みの足画像・幾何・構図・HUDの原画像/元データSHAも照合した。監査スクリプト初回は足追跡のSHAが配列形式であることへの対応漏れで停止し、形式を確認して配列と辞書を区別するよう修正した。証拠や期待値は変更していない。103テスト成功、最終C++のDebug/Releaseは各0warning/0error、Releaseは実行していない。

残る制限は、手動/CodexによるROI・接地/可視性の判断、未校正の画素閾値、小標本、フレーミング球の近似、移動する相手の連続判定再構築、初期Idle位相、別速度/位相/地形/解像度、実入力遅延、通常FPS、Release実行。長時間非同期録画や複数周回の状態復元、単体の自然言語サービスは未実装。これらを正常合格や実装済みとはしない。デバッグ窓がProfilerを覆う小さな問題も未修正で記録し、不具合ゼロを完成条件に置き換えていない。

文書差分は、規約の「自動テストなし」と現行テスト群、古いDESIGNの常時1倍/Combat独自時計廃止と現行速度連動/倍率時計、手順の起動cwd=DirectX12とrunnerのx64/Debug、全ソースBOM指定と既存PythonのBOMなし、10/21の踏み替え比較OFF記録と現行既定ON、過去FeatureのProduction Loop待機と今回の直接承認QA、SpecialMove注釈の「仮実装・3クリップ順再生」と現行単一クリップ+MainSceneの演出経路。現行を根拠に判断し、別WIPの設計/規約ファイルやDirector専用ファイルは改変していない。
