# Current Task — Level Editorへの3D移動ギズモ導入(Phase 2)

## Goal

Phase 1(コミットa46ddba)で導入したシーンヒエラルキー・選択状態・Inspectorを前提に、
3Dビューポート上で選択中のオブジェクトをX/Y/Z軸のドラッグハンドルで直接移動できる
「移動ギズモ(Translate Gizmo)」を追加する。今回は移動のみ(回転・拡縮ギズモは
Phase 3として対象外)。

## Why Now

ユーザー要望。「Position/Rotation/Scaleを数値入力するしかなく、ギズモでマウス
ドラッグして動かせない」という不満点への対応(Phase 1のAskUserQuestionで
最優先の不満点として挙がった)。

## 前提知識(着手前に読むこと)

- `SourceCode/10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h/.cpp`:
  ワイヤーフレーム(LINELIST)描画の既存パターン。ギズモの軸表示もこれに倣う。
- `SourceCode/99_Utility/Debug/Imgui/LevelEditor.h/.cpp`:
  Phase 1で追加した`eSelectedType`/`m_SelectedIndex`と、`m_Objects`/
  `m_Primitives`/`m_EnemySpawns`/`m_PlayerSpawn`/`m_BossSpawn`。
- `SourceCode/00_Game/50_Input/Mouse/Mouse.h`、`SourceCode/00_Game/50_Input/Input.h`:
  マウス座標取得(`Input::GetClientCursorPosition()`等)の既存API。
- `SourceCode/00_Game/30_Camera/00_Base/CameraBase.h`:
  `GetViewProjMatrix()`。ワールド座標→スクリーン座標への投影に使う。

## Required Behavior

### 1. ギズモ描画(新規: `GizmoRenderer`または`LevelEditor`内に直接実装。設計はCoder判断)

選択中のオブジェクト(`eSelectedType::None`以外)がある場合、そのワールド座標を
原点として、X軸(赤)・Y軸(緑)・Z軸(青)の3本の矢印線を描画する:

- 各軸は長さ2〜3ユニット程度の直線+先端に小さい矢印(単純な三角形2本の線でも良い。
  厳密な3D矢印形状は不要)。
- `DebugColliderRenderer`と同じ構造(RootSignature 1枚+CBV1つ、LINELIST、
  深度テスト無効(常に手前に見えるように. コライダー可視化と同じ理由))で良い。
- 現在ホバー中/ドラッグ中の軸は色を明るくする等でハイライトする
  (ユーザーが今どの軸を掴んでいるか視覚的にわかるようにする)。

### 2. ヒットテスト(スクリーン空間近似)

毎フレーム、選択中オブジェクトがあれば以下を行う:

1. オブジェクトのワールド座標と、そこからX/Y/Z各軸方向に一定距離
   離れた点をそれぞれ`CameraBase::GetViewProjMatrix()`でスクリーン座標へ投影する。
2. 現在のマウスカーソル位置(`Input::GetClientCursorPosition()`)と、
   オブジェクト中心→各軸方向のスクリーン空間上の線分との距離を計算し、
   一定ピクセル閾値(例: 10px)以内で最も近い軸を「ホバー中の軸」とする。
3. `ImGui::GetIO().WantCaptureMouse`が`true`の間(ImGuiパネル操作中)は
   ギズモのヒットテスト・ドラッグ処理を一切行わない(UI操作と競合させないため)。

### 3. ドラッグ処理

- ホバー中の軸がある状態で左クリック押下(`Input::IsKeyDown`相当。既存の
  マウスボタン入力APIを確認して使うこと)を検知したら、その軸を「ドラッグ中」に
  固定し、ドラッグ開始時のオブジェクト位置とマウス位置を保持する。
- ドラッグ中は毎フレーム、選択軸のワールド空間の直線(オブジェクト中心を通り
  軸方向へ伸びる直線)上で、現在のマウス位置に最も近い点を求め
  (カメラ位置から出るレイと直線の最近接点計算)、ドラッグ開始位置からの
  差分をオブジェクトのPositionへ加算する。
- 左クリック解放でドラッグを終了する。
- ドラッグ中は、Phase 1のInspectorに数値入力しているのと同じ`Position`
  フィールドを更新すること(表示元は同じデータ、更新経路が増えるだけ)。

## Non Goals

- 回転・拡縮ギズモ(Phase 3)。
- 平面ドラッグ(XY/YZ/XZ平面上での2軸同時移動) — 単軸ドラッグのみで良い。
- スナップ(グリッドへの吸着)。
- ギズモのサイズをカメラ距離に応じて一定の見た目サイズへ自動調整する処理
  (画面上での見た目の大きさが一定になるようにする、いわゆる「カメラ距離補正」)
  — 対象外。固定ワールドサイズで良い(遠いと小さく見える状態で構わない)。
- `LevelPrimitiveDesc`のScale(サイズ)自体をギズモで変更する機能は対象外
  (Position移動のみ)。

## Acceptance Criteria

- Level EditorでHierarchyから何か選択すると、3Dビューポート上にそのオブジェクトの
  位置を原点としたX/Y/Z軸のギズモが表示される。
- いずれかの軸をマウスでドラッグすると、その軸方向にのみオブジェクトが移動し、
  Inspectorの数値表示にも反映される。
- ImGuiパネル(Hierarchy/Inspector等)を操作している間は、ギズモが誤って
  反応しない。
- 何も選択していない状態ではギズモは表示されない。
- 既存の保存/読込・レンダリング・コリジョン挙動(Phase 1・プリミティブ配置機能含む)
  は壊れていない。
- Debug|x64ビルド 0警告0エラー。

## Priority

HIGH(ユーザー直接依頼)

## Scope

- 新規ファイルが必要な場合は`SourceCode/10_Ggraphic/20_Render/`配下
  (`DebugColliderRenderer`/`PrimitiveMeshRenderer`と同じ階層)に置くこと。
- 主に: `SourceCode/99_Utility/Debug/Imgui/LevelEditor.h/.cpp`
  (ギズモの表示要求・ヒットテスト結果の反映)
- 上記以外のファイル(LevelData.h、MainScene等)は変更しないこと
  (既存のPosition/Rotation/Scaleフィールドをそのまま更新するだけで、
  データ構造自体の変更は不要なはず)。

## Known Constraints

- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 新規`.cpp`/`.h`ファイルは`DirectX12.vcxproj`/`.vcxproj.filters`へ登録すること。
- 着手前に`git status`で未コミット変更がないか確認すること。
- マウス入力の取得は既存の`Input`/`Mouse`クラスのAPIを使うこと
  (新しい入力取得の仕組みを発明しないこと)。
- GPU関連の新規リソース作成が必要な場合、`WaitForSingleObject`にINFINITEを
  使わないこと(直近の既知バグ修正[コミット98e5701]を踏襲。`DirectX12::
  UploadBufferSync`/`UploadBuffersSync`等の既存ヘルパーを再利用すること)。
