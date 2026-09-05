# Current Task — PrimitiveMeshRendererが何も描画しないバグの調査・修正

## Goal

`SourceCode/10_Ggraphic/20_Render/Primitive/PrimitiveMeshRenderer.{h,cpp}`
(前タスクで新規実装したレベルプリミティブ描画)が、**データ的には正しく登録されているにも
関わらず画面に一切描画されない**バグを直してほしい。

## 症状

`Data/Json/Level/main.json`に以下の`Primitives`エントリを追加し実機起動すると:

```json
"Primitives": [
  { "Shape": "Box", "Position": [0.0, 1.0, 0.0], "RotationDeg": [0,0,0], "Scale": [10.0, 10.0, 10.0], "Color": [1.0, 0.1, 0.1, 1.0], "HasCollision": false }
]
```

Player初期位置(0,0,0)を丸ごと覆うはずの10x10x10の赤い箱を置いても、**プレイヤーキャラクターが
一切隠れず、画面上に赤い箱がまったく見えない**(実機スクリーンショットで確認済み)。

## これまでの切り分けで判明していること(すべて実機で確認済み)

1. **データパイプラインは正しい**: `MainScene::Draw()`内に一時的にログを仕込み、
   `m_LevelPrimitiveInstances.size()`と各インスタンスの`Desc.Position`を出力したところ、
   JSON通りの正しい値(`size()=1`, `pos=(0,1,0)`)がログに出た。つまり
   `LevelData::Parse` → `MainScene::LoadLevelFromJson`の`m_LevelPrimitiveInstances`構築 →
   `MainScene::Draw()`の`RegisterPrimitive()`呼び出しまでは正常に動作している。
2. **リソース作成は例外を投げていない**: `PrimitiveMeshRenderer`のコンストラクタ内
   (`CreatePipeline()`/`CreateMeshes()`/定数バッファ作成)はすべて`MyAssert::IsFailed`で
   ラップされており、失敗時は`std::runtime_error`を投げる実装(`Assert.inl`で確認済み)。
   アプリはクラッシュせず正常に動き続けているため、ルートシグネチャ・PSO・頂点/インデックス
   バッファ・定数バッファの作成はすべて成功していると考えられる。
3. **以下を個別に変更しても症状は変わらなかった(すべて実機で再確認済み)**:
   - カリングを`D3D12_CULL_MODE_NONE`に変更(巻き順問題の切り分け) → 変化なし
   - 深度テストを`D3D12_COMPARISON_FUNC_ALWAYS`に変更(深度棄却の切り分け) → 変化なし
   - `Draw()`内で`RSSetViewports`/`RSSetScissorRects`を`m_Dx12.GetMainViewport()`/
     `GetMainScissorRect()`で明示的に設定(ビューポート未設定の切り分け) → 変化なし
     (この変更自体は正しい実践なのでそのまま残してよい)
4. **参考にした`DebugColliderRenderer`との構造上の違い**: `DebugColliderRenderer`は
   ワールド座標を直接頂点に焼き込み、カメラの`ViewProj`のみを定数バッファに積んで
   `LINELIST`で描画する。`PrimitiveMeshRenderer`は単位メッシュ+`World*ViewProj`を
   インスタンスごとの定数バッファスロットに積んで`TRIANGLELIST`で描画する方式であり、
   構造が異なる。**`DebugColliderRenderer`自体が現在の実機で実際に何か描画しているか
   (コライダー可視化が見えるか)は未確認**なので、切り分けの参考にする際は要注意。
5. 行列の合成順は確認済みで問題なさそうに見える: `Transform::GetMatrix()`は
   `Scale * Rotation * Translation`(行ベクトル規約でのSRT順、`99_Utility/Transform/Transform.h:46`)、
   `CameraBase::GetViewProjMatrix()`は`m_View * m_Proj`(`CameraBase.cpp:68-71`)。
   `PrimitiveMeshRenderer::Draw()`は`XMMatrixTranspose(request.World * view_proj)`を
   定数バッファへ書き込み、HLSL側は`mul(float4(input.Position,1), WorldViewProj)`
   (`Data/Shader/Primitive/PrimitiveVertex.hlsl`)。教科書通りの組み合わせに見えるが、
   実際に描画されない以上、どこかに見落としがあるはず。

## 調査してほしいこと

上記の切り分けだけでは原因を特定できなかった。以下を中心に、コードを直接読んで
原因を突き止めてほしい:

1. **`m_Dx12.GetCommandList()`が返すコマンドリストの妥当性**: `DirectX12.cpp`の
   `GetCommandList()`(677行目付近)は`tls_pRecordingParallelCmdList`が非nullならそれを、
   そうでなければ`m_pCmdLists[m_ActiveMainListIndex]`を返す。`MainScene::Draw()`内で
   `PrimitiveMeshRenderer::Draw()`を呼んでいる時点(レベル静的オブジェクト描画の直後、
   パーティクル描画の直前)で、`m_ActiveMainListIndex`が指しているリストが、実際に
   `DirectX12::EndDraw()`の`RenderBatchOrder::Build()`で組み立てられ`ExecuteCommandLists()`
   に渡されるリスト群に含まれているか、含まれる順序が正しいかを確認すること。
   もし呼び出しタイミングの都合で「記録はされるが実行バッチに含まれない」
   「間違った順序で実行され後続の処理で上書きされる」状態になっていれば、まさに
   「登録データは正しいのに何も描画されない」症状と一致する。
2. **PSO/ルートシグネチャの実際の内容確認**: `_DEBUG`ビルドではD3D12デバッグレイヤーが
   有効(このプロジェクトの既知の設定. `D3D12SDKLayers`関連スレッドの存在で確認済み)。
   `PrimitiveMeshRenderer`のPSO作成・Draw呼び出し周辺でD3D12デバッグレイヤーの
   警告/エラーが出ていないか(Visual StudioでアタッチしてOutputウィンドウを見る、
   または`ID3D12InfoQueue`経由でメッセージを取得する等)確認すること。
   カリング/深度/ビューポートを変えても症状が変わらなかったことから、そもそも
   Draw Call自体がGPUに正しく届いていない可能性が高い。
3. **`DebugColliderRenderer`が現在も機能しているかの確認**: 何らかのコライダー
   (例:Player/Bossの`m_BodyCollider`)を可視化させて、ワイヤーフレームが実際に
   画面に出るか確認すること。もし`DebugColliderRenderer`も同様に何も描画しなくなって
   いるなら、これは`PrimitiveMeshRenderer`固有の問題ではなく、レベル静的オブジェクト
   描画パス以降で何か共通の問題(コマンドリスト/RTV/ステート)が起きている可能性が高い。
   逆に`DebugColliderRenderer`は正常に見えるなら、両者の実装差分(単位メッシュ+
   per-instance CBV vs ワールド座標焼き込み+単一CBV、TRIANGLELIST vs LINELIST等)に
   絞って原因を探すこと。
4. **`.mstc`静的レベルオブジェクト自体が見えているかの確認**: 今回の調査中、
   `Data/Json/Level/main.json`の`Objects`(ArenaFloor.mstc/ArenaRing.mstc/Cube.mstc)も
   実は一度も画面上で目視確認できていない(常に背景が真っ黒に見える環境だった)。
   これがこのゲームの正常なカメラ・ライティング(暗い演出)なのか、それとも
   静的レベルオブジェクト自体も描画されていない别の問題があるのか、切り分けてほしい。
   もし後者であれば、`PrimitiveMeshRenderer`固有のバグではなく、
   `if (!m_LevelActors.empty() && m_pMstcRenderer) { ... }`ブロック
   (`MainScene.cpp`の1149行目付近)以降のどこかに共通原因がある可能性がある。

## Non Goals

- 見た目・形状生成ロジック(頂点/インデックス生成コード)自体は変更不要
  (座標・トポロジは目視でも数値でも妥当に見えるため、優先度は低い)。
- コリジョン(`StaticGeometry`グループ・押し出し処理)は前タスクで実装済み、
  今回はスコープ外(ただしDrawが直ったら実機での動作確認は歓迎)。

## Acceptance Criteria

- `main.json`にBox等の`Primitives`エントリを追加し実機起動すると、指定した位置・色・
  サイズで実際に画面に表示される(スクリーンショット等の証跡を残すこと)。
- Debug|x64ビルド 0警告0エラー。
- 原因が判明したら、それが`PrimitiveMeshRenderer`固有の問題か、それとも
  レベル描画パス全体に関わる既存の問題かを明記すること(前者ならこのファイルのみ
  修正、後者なら影響範囲をNotesに記載しClaude側で追加のスコープ判断を行う)。

## Priority

HIGH(ユーザー直接依頼の機能が現状動作しない状態のため)

## Scope

- 主に: `SourceCode/10_Ggraphic/20_Render/Primitive/PrimitiveMeshRenderer.h/.cpp`,
  `Data/Shader/Primitive/PrimitiveVertex.hlsl`, `Data/Shader/Primitive/PrimitiveColorPixel.hlsl`
- 調査の結果、`MainScene.cpp`/`DirectX12.cpp`側に原因がある場合はそちらの修正も
  許可する(ただし変更は原因箇所に留め、無関係な既存コードは触らないこと)。

## Known Constraints

- vcxprojへの新規ファイル登録は前タスクで完了済み(今回は既存ファイルの修正が中心のはず)。
- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 着手前に`git status`で未コミット変更がないか確認すること
  (現在`PrimitiveMeshRenderer.cpp`にカリング無効化+ビューポート明示設定の差分のみが
  コミット待ちの状態のはず、それ以外は前回タスクの内容がすでにコミット可能な状態にある)。
- 実機確認可能な環境である前提(スクリーンショット等での証跡提出を必須とする).
