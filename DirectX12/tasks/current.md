# Current Task — Player走行の距離駆動再生（第1段階）

> 過去タスクの記録（2026-11-02整理）。以下は当時の依頼で、再実行用の指示ではない。
> 現在の採用クリップは `player_run_speed8_stride_v4`。移動量から再生倍率を決め、Run退出時に1.0へ戻す。
> `MmdlActor::SetPlaybackSpeed()`は0も受理する。下記の素手クリップ維持・0以下の扱いは当時の状態。

## Goal

Playerの移動量とその場走りクリップの再生位相を対応させる。今回は`Run`状態だけを対象にし、他の戦闘・回避アニメーションは変更しない。

## Context

- 現在の`Run::Enter()`は未コミットの変更で`mixamo_unarmed_run_trial`を再生している。この行を維持すること。
- このMixamoクリップはインポート時に腰のXZ移動を除去したin-placeクリップ。クリップ内のルート移動距離を直接使う方式は成立しない。
- `Run::CalculateMoveVec()`が毎フレームのワールド移動量を計算し、`Run::LateUpdate()`がそれをPositionへ加える。
- `MeshObject::SetAnimPlaybackSpeed()`でアニメーション速度を変更できる。ただし`MmdlActor::SetPlaybackSpeed()`は0以下を1.0へ丸める。
- 作業ツリーには他ラインの未コミット変更が多数ある。特に`Run.cpp`のクリップ名変更は絶対に失わないこと。

## Required Behavior

1. 実際の水平移動距離を使ってRunクリップの再生速度を決める。時間スケール中にも移動とアニメーションの相対速度が崩れないこと。
2. 最大入力時の速度だけでなく、アナログ入力の中間値でも歩幅と移動速度のずれを減らす。速度倍率は破綻しない範囲にクランプする。
3. Runから他状態へ出る時は再生速度を1.0へ戻し、攻撃・回避クリップに倍率を持ち越さない。
4. 基準となる「クリップの想定移動速度」は根拠を説明できる値にする。既存データから推定できなければ暫定調整値と明記し、今回の効果と限界を報告する。任意の値を正解として扱わない。

## Scope

- 編集可能: `SourceCode/00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/10_Run/Run.cpp`, `Run.h` のみ。
- 他ファイルの変更が必要と判断したら、勝手に編集せず報告する。
- `git commit`、`git push`、未コミット変更の破棄は禁止。
- `.ai-project/`のProduction Loopとは独立した直接依頼。`WAITING_DIRECTOR`を理由に停止しない。

## Acceptance Criteria

- 現在の`mixamo_unarmed_run_trial`再生を維持し、Run中の移動量から再生倍率を更新する。
- Run退出時に倍率が1.0へ戻る。
- Debug|x64ビルド0警告0エラー。実機確認できない場合は未確認と報告する。
- UTF-8 BOM、`using`禁止、既存コメントの語調を守る。
