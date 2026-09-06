# Current Task — Scene ViewでプリミティブがDebugCamera基準で描画されない不具合の修正

## Goal

直前のタスク(Game View + Scene View同時描画。コミット前、作業ツリーに変更あり)の
レビューで発見したバグを修正する: **配置済みプリミティブ(Box/Plane/Sphere/
Cylinder)がScene View(DebugCamera視点の2パス目)に一切描画されない。**

## Why Now

レビュー中に発見。ユーザー承認前のコードレビュー段階での指摘。

## 原因(調査済み)

`SourceCode/10_Ggraphic/20_Render/Primitive/PrimitiveMeshRenderer.cpp`の
`Draw()`は、他のRenderer(`MMdlActor`/`MstcActor`/`SpriteRenderer`等)と違い、
`DirectX12::GetSceneConstantBuffer()`/`GetMappedSceneData()`(2パス目実行中は
`m_bDrawingEditorPass`により自動的にエディター用バッファへ切り替わる仕組み)を
一切使っていない。代わりに`CameraManager::GetActive()`から直接
`GetViewProjMatrix()`を取得して自前でWorldViewProjを計算している
(`PrimitiveMeshRenderer.cpp`163行目付近)。

2パス目(Scene View)実行中、`DebugCamera`はUnity風の「常時Tickするが
アクティブにはしない」設計(直前のタスクで意図的にそう実装した。プレイヤーの
通常操作と衝突させないため)のため、`CameraManager::GetActive()`は引き続き
ゲームカメラ(Third/LockOn)を返す。結果、`PrimitiveMeshRenderer::Draw()`は
2パス目でも常にゲームカメラ視点のWorldViewProjを計算してしまう。

さらに、`MainScene::DrawSceneContents(bool UseParallelRecording)`
(`SourceCode/00_Game/00_Scene/10_Main/MainScene.cpp`)側は、2パス目
(`UseParallelRecording == false`)では`RegisterPrimitive()`の呼び出しを
スキップしている(ギズモ登録と同様、2パス目で登録し直す必要はないという
判断だったが、これが裏目に出た)。ところが`PrimitiveMeshRenderer::Draw()`は
呼び出し末尾で`m_Pending.clear()`しており、1パス目の`Draw()`呼び出し時点で
既にリストが空になる。そのため2パス目で`Draw()`が呼ばれた時点では
`m_Pending`が空で、`if (m_Pending.empty() ...) return;`により**即座に
何も描画せず終了する**(プリミティブが2パス目では完全に非表示になる)。

## Required Behavior

1. `PrimitiveMeshRenderer::RegisterPrimitive()`/`Draw()`が
   `CameraManager::GetActive()`に依存しないよう変更する。`Draw()`に
   `const DirectX::XMMATRIX& ViewProj`引数を追加し、呼び出し側が渡した
   行列でWorldViewProjを計算するようにする(`PrimitiveMeshRenderer.h/.cpp`)。
   - `#include "00_Game/30_Camera/99_Manager/CameraManager.h"`等、
     `CameraManager`/`CameraBase`への依存が不要になるなら削除してよい。
2. `MainScene::DrawSceneContents(bool UseParallelRecording)`側:
   - `RegisterPrimitive()`の呼び出しを**両方のパスで**行うようにする
     (`if (UseParallelRecording)`ガードを外す。プリミティブは軽量なので
     毎パス再登録して問題ない)。
   - `Draw()`呼び出し時に渡すView/Proj行列を、パスに応じて切り替える:
     1パス目は現在アクティブなカメラ(`CameraManager::GetActive()`)の
     `GetViewProjMatrix()`、2パス目(`UseParallelRecording == false`)は
     `m_pDebugCamera->GetViewMatrix() * m_pDebugCamera->GetProjMatrix()`
     相当(`CameraBase`が提供する既存のView/Proj取得APIを確認して使うこと。
     `GetViewProjMatrix()`という名前のヘルパーが`CameraBase`にあるなら
     `DebugCamera`でもそのまま使えるはず)。
3. デバッグコライダー(ギズモ含む)の登録を2パス目でスキップする既存の挙動
   (`m_upPlayer->DrawDebugColliders()`等)はそのままでよい。今回はプリミティブ
   の可視性の問題のみを対象とする。

## Non Goals

- Level Editorのギズモ操作をScene View(DebugCamera視点)側で使えるようにする
  ことは引き続き対象外(直前のタスクのNon Goalsのまま)。
- プリミティブの当たり判定・その他ロジックの変更は不要(描画パスの入力を
  直すだけ)。

## Acceptance Criteria

- Level Editorで配置したプリミティブ(Box/Plane/Sphere/Cylinder)が、
  Game View・Scene Viewの両方に、それぞれ正しいカメラ視点で表示される。
- 既存の全機能(移動ギズモ、ヒエラルキー、通常のゲームプレイ、Game Viewの
  見た目)が壊れていない。
- Debug|x64ビルド 0警告0エラー。

## Priority

HIGH(直前タスクのレビュー指摘。ユーザー確認前に修正する)

## Scope

- `SourceCode/10_Ggraphic/20_Render/Primitive/PrimitiveMeshRenderer.h/.cpp`
- `SourceCode/00_Game/00_Scene/10_Main/MainScene.cpp`
  (`DrawSceneContents()`内のプリミティブ描画呼び出し箇所のみ)
- 上記以外のファイルは変更しないこと。

## Known Constraints

- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 着手前に`git status`で現在の作業ツリーの変更(直前タスクの未コミット分)を
  確認すること。既存の変更を破棄しないこと。
- このタスクはLead Developer(Claude Code)からの直接依頼であり、
  `.ai-project/`配下のProduction Loop・`next_feature.md`・Director承認
  ワークフローとは完全に無関係です。着手前や作業中に`production_loop.py`を
  実行して`WAITING_DIRECTOR`等のゲートを理由に停止しないでください。
