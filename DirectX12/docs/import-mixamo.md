# Mixamo → Player アニメーション変換

MixamoからFBXをダウンロードした後、Blender 5.1以降が入ったWindowsで実行する。ログインやダウンロードの自動化は行わない。Mixamo骨格のY上・Z上はボーンの向きから判別する。

```powershell
cd C:\Users\green\source\C++\DirectX\DirectX12
pwsh -File scripts\import-mixamo.ps1 -InputFbx "C:\Users\green\Downloads\Unarmed Run Forward.fbx" -ClipName mixamo_unarmed_run
```

`Data/Model/mmdl/mstc/player__mixamo_unarmed_run.mclp`ができる。既存の`player.mskn`に対してMixamoの22ボーンを対応付け、腕の基準姿勢差を補正する。Debug/Releaseの実行フォルダーが存在すれば同じクリップをコピーし、SHA-256で一致を確認する。新しいクリップを読むにはゲームを再起動する。

クリップはモデル読み込み時に内部名で登録される。ゲーム中の状態に割り当てる場合は、その状態の`ApplyNamedClip("mixamo_unarmed_run")`を変更する。双剣試験クリップの比較再生手順は末尾の「Debug の MotionCompare プローブで再生する」を参照する。

## オプション

```powershell
# 出力せず、ボーンと変換結果を検証する
pwsh -File scripts\import-mixamo.ps1 -InputFbx "C:\path\animation.fbx" -ClipName test_run -DryRun

# 同名クリップを意図的に更新する
pwsh -File scripts\import-mixamo.ps1 -InputFbx "C:\path\animation.fbx" -ClipName test_run -Force

# 攻撃など、腰の水平移動をクリップ内に残したい場合
pwsh -File scripts\import-mixamo.ps1 -InputFbx "C:\path\attack.fbx" -ClipName mixamo_attack -KeepHipMotion

# Blenderが自動検出できない場合
pwsh -File scripts\import-mixamo.ps1 -InputFbx "C:\path\animation.fbx" -ClipName test_run -BlenderPath "C:\path\blender.exe"

# FBX先頭の基準姿勢やカウントインを除いて取り込む場合
pwsh -File scripts\import-mixamo.ps1 -InputFbx "C:\path\animation.fbx" -ClipName test_run -StartFrame 120

# 末尾に先頭姿勢の重複があるループを、終端キー1枚で滑らかにつなぐ場合
pwsh -File scripts\import-mixamo.ps1 -InputFbx "C:\path\run.fbx" -ClipName test_run_loop -StartFrame 1 -EndFrame 22 -CloseLoop
```

`-StartFrame`はFBXのアクション上の元フレーム番号。省略時は先頭から変換する。素材ごとに基準姿勢区間の長さが違うため、開始姿勢を確認して指定する。

`-CloseLoop`は選んだ最終フレームの次の時刻に先頭姿勢のキーを置く。元FBXの末尾に先頭姿勢が重複している場合は、重複部分を`-EndFrame`で除いてから使う。非ループの攻撃には付けない。

通常は腰の水平移動を除く。Player本体の移動とアニメーション内の移動が二重にならないため。上下動は残す。`-KeepHipMotion`はクリップ内の水平移動も必要な場合だけ使い、ループ境界の位置飛びを実機で確認する。

通常変換では Mixamo 型と、対応表にある UE 骨格を読み込める。アニメーションや必須ボーンが欠けている場合はエラーで止まる。手指・衣装など22ボーン以外はPlayerのバインド姿勢を継承する。素手用モーションを双剣のPlayerへ適用した場合、腕の方向が合っても握り方・剣の軌道までは自動調整されない。足接地や足滑りも別途実機確認が必要。

## V4 の双剣斬撃を同じ握りで試す

リポジトリのルートから実行する。Blender 5.1.2 で検証した。購入済み Mixamo 版 ZIP の IP から Combo1 Stage1 と Combo2 Stage1 を一時展開し、30 fps で全身を焼く。左右の手首には Combo1 のフレーム1から求めた固定回転を使う。再実行時は既存ファイルが生成結果と一致する場合だけ通る。`--runtime` はリポジトリ直下と `DirectX12` 配下の `x64/{Debug,Release}/DirectX12.exe` を探索する。見つけた実体ごとに Player 骨格を照合し、exe のディレクトリから見た `Data/Model/mmdl/mstc` へ配置して SHA-256 を確認する。ログの `RUNTIME` に対象 exe と配置先が出る。

```powershell
$blender = 'C:/Program Files/Blender Foundation/Blender 5.1/blender.exe'
$archive = 'E:/FreeGetResource/Animation/dualswordanimationv4_mixamo.zip'
$evidence = '.ai-project/technical/imports/DualSwordAnimationV4/blade_trial_1202/measurement1'
& $blender -b --factory-startup --python-exit-code 1 -P DirectX12/scripts/check_mixamo_sword_trials.py -- --archive $archive --evidence $evidence --runtime
```

候補名は `mixamo_v4_blade_combo1_stage1_trial_v1` と `mixamo_v4_blade_combo2_stage1_trial_v1`。同一 FBX の従来変換は証跡フォルダーの `player__*_before.mclp`。既存の同じ攻撃名の UE 版はフレーム数やリグが異なる。別の V4 Mixamo 型 IP 斬撃へ使う場合は `retarget_mixamo_swords.py` に `--fbx`、`--skeleton`、`--output` を渡す。既定の校正 FBX は展開済みの `DualSwordAnimationV4/IP/A_DualSwordAnimationV4_AttackCombo1_Stage1_IP.FBX`。別の場所へ展開した場合は `--calibration-fbx` で同じファイルを指定する。出力は新しい `player__<名前>.mclp` にする。この握り設定は同じ手ボーン軸を持つ素材と現行の Player 剣頂点に対応する。

### 証跡の読み方

- `report.json` に入力と出力の SHA-256、左右の固定回転、全尺の平均・95パーセンタイル・最大誤差を保存する。`before` は従来の Mixamo 変換、`palm` は既存の全身・掌合わせ、`after` はそこに双剣の手首補正を加えた候補。
- 元の2本には握った指だけがある。順手を仮定し、人差し指と小指の各4関節の中心を結んだ線を柄の長軸、手首から指の付け根へ向かう方向を符号付きの刃幅の基準とした。Player では実際の柄・切先・刀身両側の頂点をスキニングスロットで手首座標へ戻した。先端を1軸だけ合わせる方法では残るロールもこの2軸で決まる。
- 検査は元 FBX の中指・薬指の曲がりから毎時点の軸を推定し、読み戻した MCLP の FK で動かした実メッシュの柄頭・切先・別断面の刃幅と比較する。刃幅は正負を区別する。ロールは切先方向を最短回転で揃えた後の符号付き残差。合格条件は各手で3種類の角度の最大が10度以内、各平均が従来変換より小さいこと。これはこの指基準での試験値。
- `trajectory.csv` に毎キーと中間時刻の左右の方向、幅、符号付きロール、剣先位置を記録する。位置は腰を原点とする Player モデル単位。元側の仮想剣先は指輪郭の中心から Player 相当の剣長を伸ばし、手の位置には腰高の比を使う。体格差・握り中心の仮定が軌道の残差に含まれる。
- 作者見本の右側の構えでは、画面左の手の刀身が細い線に見え、反対の手では明るい面が見える。左側の構えでは両刀が画面の左右へ伸びる。手ごとに柄の出る側と刀身の見かけの幅を確認する目印になる。見本にはクリップ名・位相・カメラ姿勢の記載がない。作者の3D取り付け角と、Player の見た目の一致は別途目視判断が必要。

2026-12-02 の試験結果。Combo1 は42キー・83時点、Combo2 は34キー・67時点。角度は各手の全時点における絶対誤差の平均、位置は最大誤差。長軸と刃幅の符号は順手・拳側へ刃幅を向ける仮定に依存する。

| 斬撃 | 手 | 剣先方向 補正前→後 | 刃幅方向 補正前→後 | ロール 補正前→後 | 剣先位置 補正前→後 |
|---|---|---:|---:|---:|---:|
| Combo1 | 左 | 88.20°→4.63° | 69.30°→3.73° | 85.56°→3.57° | 2.595→0.116 |
| Combo1 | 右 | 92.98°→1.01° | 96.92°→3.20° | 91.40°→3.12° | 1.981→0.050 |
| Combo2 | 左 | 102.50°→4.63° | 63.54°→3.73° | 41.17°→3.57° | 2.165→0.115 |
| Combo2 | 右 | 95.11°→1.01° | 81.15°→3.20° | 101.62°→3.12° | 1.877→0.054 |

Combo2 の中間キーで左右それぞれの手首に刀身長軸回りの90°を加えた感度検査では、剣先の方向差が0.00001°未満でも刃幅の回転を90.00°と検出した。この操作はメモリ上で行った。

### 頭部を避ける v2 の再生成

```powershell
$v2Evidence = '.ai-project/technical/imports/DualSwordAnimationV4/blade_trial_1202/measurement2'
& $blender -b --factory-startup --python-exit-code 1 -P DirectX12/scripts/check_mixamo_sword_trials.py -- --archive $archive --evidence $v2Evidence --head-clearance --runtime
```

v1 の Combo1 は独立した頭部表面検査で右剣が 0.467～0.533 秒の5時点で交差した。v2 は両クリップを同じルールで処理する。スキニング後の頭部三角形と剣の三角形を元キー間の4分点で調べ、交差付近だけに腕の位置補正を掛ける。候補方向はモデルの前、前と手の外側の中間、手の外側。各方向で交差が消える移動量を0.002モデル単位刻みで探索し、同じ接触区間で最大移動量が最小の候補を選ぶ。探索上限は0.10単位。前後3キーで補正を減衰させ、既存の肘の曲がる側と腕の長さを使って肩から手首までを二関節で解き、手首のワールド回転を戻す。

- Combo1 は右腕のキー12～19（先頭が0）、最大移動0.0620単位。左腕の補正は0。右剣先軌道長は v1 の9.9034から9.8949へ変化し、元の指基準との最大位置差は0.0499から0.0591へ増えた。
- Combo2 は左右とも補正0。v2 は別名で同一姿勢を保持する。
- 別の同型斬撃1本に適用する場合も、前述の `retarget_mixamo_swords.py` に `--head-clearance` を付ける。書き戻した候補に頭部交差が残った場合は出力を中止する。
- `report.json` の `adjusted_keys` に補正の手・キー・方向・実移動量、`head_audit` に書き戻したクリップの頭部三角形との交差時刻を保存する。元キー間8分割の検査は Combo1 の329時点・Combo2 の265時点とも左右0件。`*_delta.json` は v1 に対する剣先方向・刃幅・剣先位置の変化。全身の干渉や連続時間全体の無交差はこの検査の対象外。

### 単体 FBX から v2 を作るコマンド

次の PowerShell はリポジトリルートで実行できる。Combo1 を単体で変換し、一時フォルダーの MCLP と受領済み v2 を同じ内部クリップ名で比較する。新しい斬撃では `$inputFbx` と `$clipName` を差し替え、最後の受領済み v2 との比較を省く。左右の固定設定を維持するため、`$calibrationFbx` は Combo1 のまま使う。

```powershell
$blender = 'C:/Program Files/Blender Foundation/Blender 5.1/blender.exe'
$calibrationFbx = '.ai-project/technical/imports/DualSwordAnimationV4/IP/A_DualSwordAnimationV4_AttackCombo1_Stage1_IP.FBX'
$inputFbx = $calibrationFbx
$clipName = 'mixamo_v4_blade_combo1_stage1_trial_v2'
$leaf = 'player__' + $clipName + '.mclp'
$outputFile = Join-Path (Join-Path $env:TEMP 'senzan-single-fbx') $leaf
& $blender -b --factory-startup --python-exit-code 1 -P DirectX12/scripts/retarget_mixamo_swords.py -- --fbx $inputFbx --calibration-fbx $calibrationFbx --skeleton DirectX12/Data/Model/mmdl/mskin/player.mskn --head-clearance --output $outputFile
if ($LASTEXITCODE -ne 0) { throw '単体 FBX 変換に失敗しました' }
$accepted = Join-Path 'DirectX12/Data/Model/mmdl/mstc' $leaf
if ((Get-FileHash $outputFile).Hash -ne (Get-FileHash $accepted).Hash) { throw '受領済み v2 と一致しません' }
Get-FileHash $outputFile
```

単体入口は指定した MCLP だけを書き出す。既存の試験クリップを再現するにはクリップ名まで揃える必要がある。MCLP は内部にこの名前を含む。

この PC の実ゲームはリポジトリ直下の `x64/Debug/DirectX12.exe` を使う。単体変換した別名の候補をプローブで再生する場合は、上のコマンドの `$outputFile` を `Join-Path 'x64/Debug/Data/Model/mmdl/mstc' $leaf` にして生成する。WinMain は exe の親を作業ディレクトリにする。

Director による v2 実機確認では、Combo1 は43フレーム、Combo2 は35フレームを各2視点で完走した。独立した頭部交差検査も83時点・67時点および Combo1 の問題区間73時点で交差0件（Director 報告）。

Blender 5.1.2 で購入済み ZIP の IP を1本ずつ単体変換した結果。最初の2本は各 MCLP の全バイトを受領済み v2 と比較した。Combo3 は一時出力で単体入口と頭部交差検査を通した追加例。

| 単体入力 | 確認結果 | 出力 SHA-256 |
|---|---|---|
| AttackCombo1_Stage1_IP | v2 と全バイト一致 | `2353c2ddf1397abd850979f51bdf00436bc0443320b9b4afd6ae86e506bd1679` |
| AttackCombo2_Stage1_IP | v2 と全バイト一致 | `06d008cb102a0badfbdd4577dd1d7f9e470667740a9604915e2c2050439d70d8` |
| AttackCombo3_Stage1_IP | 生成・頭部検査通過 | `e38544fd6fb310eeceeb1e2c66834412b5842da381a928c59edf89f903cd6a03` |

### Debug の MotionCompare プローブで再生する

手動の比較リストには登録条件がある。Debug のプローブは `SENZAN_MOTION_PROBE` に保存先を渡すと有効になり、ロードしたクリップのうち `SENZAN_MOTION_BASELINE` と `SENZAN_MOTION_CANDIDATE` の内部名に一致するものを比較対象に加える。Director の実機記録で再生した組み合わせは次のとおり。

| 斬撃 | 左の比較元 | 右の候補 | フレーム数 |
|---|---|---|---:|
| Combo1 | `mixamo_v4_blade_combo1_stage1_trial_v1_before` | `mixamo_v4_blade_combo1_stage1_trial_v2` | 43 |
| Combo2 | `mixamo_v4_blade_combo2_stage1_trial_v1_before` | `mixamo_v4_blade_combo2_stage1_trial_v2` | 35 |

上記の2本試験で比較元を `measurement1` に生成し、v2 を `--runtime` で配置してから、リポジトリルートの PowerShell 7 で実行する。例は Combo1 の正面。Combo2 は `$combo = 2` にする。別の視点を撮る場合は `SENZAN_MOTION_YAW` の値を度数で指定する。実行ごとに新しい出力先を使う。

```powershell
$combo = 1
$baseline = "mixamo_v4_blade_combo${combo}_stage1_trial_v1_before"
$candidate = "mixamo_v4_blade_combo${combo}_stage1_trial_v2"
$exe = (Resolve-Path 'x64/Debug/DirectX12.exe').Path
$runtimeClips = Join-Path (Split-Path $exe) 'Data/Model/mmdl/mstc'
$beforeName = 'player__' + $baseline + '.mclp'
$before = Join-Path '.ai-project/technical/imports/DualSwordAnimationV4/blade_trial_1202/measurement1' $beforeName
$installed = Join-Path $runtimeClips $beforeName
if (-not [IO.File]::Exists($installed)) { [IO.File]::Copy((Resolve-Path $before).Path, $installed, $false) }
if ((Get-FileHash $before).Hash -ne (Get-FileHash $installed).Hash) { throw '比較元の内容が異なります' }
if (-not [IO.File]::Exists((Join-Path $runtimeClips ('player__' + $candidate + '.mclp')))) { throw '候補 MCLP が見つかりません' }

$capture = Join-Path $env:TEMP ('senzan-motion-' + [guid]::NewGuid().ToString('N'))
$launch = [Diagnostics.ProcessStartInfo]::new($exe)
$launch.UseShellExecute = $false
$launch.WorkingDirectory = Split-Path $exe
$launch.Environment.Remove('SENZAN_ANIMATION_SEQUENCE') | Out-Null
$launch.Environment['SENZAN_MOTION_PROBE'] = $capture
$launch.Environment['SENZAN_MOTION_BASELINE'] = $baseline
$launch.Environment['SENZAN_MOTION_CANDIDATE'] = $candidate
$launch.Environment['SENZAN_MOTION_FRAMES'] = if ($combo -eq 1) { '43' } else { '35' }
$launch.Environment['SENZAN_MOTION_YAW'] = '0'
$launch.Environment['SENZAN_MOTION_ONE_SHOT'] = '1'
$launch.Environment['SENZAN_MOTION_SPEED'] = '0'
$launch.Environment['SENZAN_MOTION_FOOT_IK'] = '0'
$launch.Environment['SENZAN_MOTION_MATCHING'] = '0'
$game = [Diagnostics.Process]::Start($launch)
$game.WaitForExit()
if ($game.ExitCode -ne 0) { throw 'MotionCompare プローブが異常終了しました' }
Get-Content -LiteralPath (Join-Path $capture 'result.txt')
```

`result.txt` の先頭が `complete` で、`baseline`、`candidate`、`frames` が表と一致することを確認する。`ONE_SHOT=1` で移動速度0の斬撃も時間が進む。画像と `feet.csv` は同じ保存先にある。
