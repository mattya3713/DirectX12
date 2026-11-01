# Mixamo → Player アニメーション変換

MixamoからFBXをダウンロードした後、Blender 5.1以降が入ったWindowsで実行する。ログインやダウンロードの自動化は行わない。Mixamo骨格のY上・Z上はボーンの向きから判別する。

```powershell
cd C:\Users\green\source\C++\DirectX\DirectX12
pwsh -File scripts\import-mixamo.ps1 -InputFbx "C:\Users\green\Downloads\Unarmed Run Forward.fbx" -ClipName mixamo_unarmed_run
```

`Data/Model/mmdl/mstc/player__mixamo_unarmed_run.mclp`ができる。既存の`player.mskn`に対してMixamoの22ボーンを対応付け、腕の基準姿勢差を補正する。Debug/Releaseの実行フォルダーが存在すれば同じクリップをコピーし、SHA-256で一致を確認する。新しいクリップを読むにはゲームを再起動する。

クリップはモデル読み込み時に自動登録され、AnimationTuningのPlayerの一覧から選べる。ゲーム中の状態に割り当てる場合は、その状態の`ApplyNamedClip("mixamo_unarmed_run")`を変更する。既存状態のアニメーションは変換しただけでは差し替わらない。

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

ボーン名・階層がMixamo標準と違うFBX、アニメーションを含まないFBX、必要なボーンが足りないFBXはエラーで止まる。手指・衣装など22ボーン以外はPlayerのバインド姿勢を継承する。素手用モーションを双剣のPlayerへ適用した場合、腕の方向が合っても握り方・剣の軌道までは自動調整されない。足接地や足滑りも別途実機確認が必要。
