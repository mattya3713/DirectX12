# MotionBricks 移動試作

Debug x64 をビルドし、専用worktree直下から既存の仮想環境の Python で起動する。外部試作の generate_acceleration.py、generate_gait_variety.py、player/verify_player.py、player/live_retarget.py と NumPy・SciPy を含む既存環境が必要。旧検証用の3モジュールは scripts/motionbricks_compat の互換処理で補う。引数のパスは使用する環境に合わせる。

~~~powershell
$trial = 'D:/SenzanTrials/MotionBricks-20261203'
$prototype = 'C:/Users/green/.codex/visualizations/2026/08/22/01a02707-518a-7d53-8363-c463b79aae48/motionbricks-accel-20261203'
& "$trial/venv/Scripts/python.exe" -B DirectX12/scripts/run_motionbricks_trial.py --trial $trial --prototype $prototype --exe DirectX12/x64/Debug/DirectX12.exe
~~~

モーション比較シーンで **WASD** が移動、**Shift** が走り、左右キーがカメラ回転。**Tab** で通常と戦闘歩行を切り替え、**F6** で既存クリップと生成姿勢を比較する。画面に実際に使用中の姿勢ソースが表示される。**F1** でシーンから戻る。再入する場合は開発メニューからモーション比較を開く。ゲーム終了時にランチャーも終了する。

シーン側で移動量を決め、生成側の水平ルートを取り除いた姿勢をモデルに適用する。比較は既存のグリッド床で行う。敵や段差との衝突は検証範囲外。確認用モデルは末尾2マテリアルにある剣を省いて描画する。足IKと腰補正は無効。

## 固定入力の比較

同じ起動コマンドに以下を追加する。

| 引数 | 内容 |
| --- | --- |
| --fixed --output CSV | 720ステップで待機・直進・走り・横移動・切り返し・停止・戦闘歩行を再生 |
| --baseline | 同じ入力で既存クリップを使用 |
| --drop-at 秒 | 生成姿勢の送信を打ち切り、クリップへ復帰するかを確認 |
| --reenter | 固定入力の途中で比較シーンを作り直し、姿勢受信が再開するかを確認 |
| --capture 新規フォルダ | 6ステップごとの画像を保存 |

CSVには要求速度と実移動速度、生成元の水平速度、生成処理時間、ゲームのフレーム時間、つま先位置が入る。滑り欄は生成側で同じつま先の接地が続いたコマの水平移動量。既存クリップの接地欄は空欄。画像保存を伴う実行のフレーム時間には撮影コストが入る。