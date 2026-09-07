# Current Task — 操作効率化: Layoutショートカット + Level Editorのキー操作

## Goal

ユーザーから「操作感や効率を考えてUIを作って」という要望を受けた3項目のうち、
今回は2つを実装する:

1. Layoutメニュー(Default/Game)切替へキーボードショートカットを追加する。
2. Level Editorの選択中アイテムに対し、削除・複製・カメラフォーカスの
   キーボードショートカットを追加する。

(3つ目の「Level EditorのHierarchy/Inspectorをパネル分割する」は別タスクとして
 後で扱う。今回は対象外)。

## Why Now

ユーザー要望。既存のLayoutプリセット機能・Level Editorの削除/複製ボタンは
機能としては存在するが、都度メニュー操作・ボタンクリックが必要で非効率、との
指摘。

## 前提知識(着手前に読むこと)

- `SourceCode/00_Game/00_Scene/10_Main/MainScene.cpp`の631〜663行目付近:
  `"Window"`/`"Layout"`メニューの実装(`ApplyLayoutPreset()`は既存)。
  F2/F3キーでのカメラ切替(345〜356行目付近)が、キー入力チェックの
  既存パターンとして参考になる(`Input::IsKeyDown(VK_F2)`等)。
- `SourceCode/99_Utility/Debug/Imgui/LevelEditor.cpp`の453〜490行目付近:
  Object/Primitive/EnemySpawnそれぞれの「複製」「削除」ボタンの既存実装
  (`m_Objects.insert/erase`等)。ロジック自体は完成しており、今回は
  キーボードから同じ処理を呼べるようにするだけでよい。
- `SourceCode/00_Game/30_Camera/30_Debug/DebugCamera.h/.cpp`: `GetForward()`/
  `SetPosition()`/`SetLook()`/`UpdateViewProjection()`(いずれも既存の
  protected/publicアクセサ。`Update()`内で同様の組み合わせを使っている)。
- `SourceCode/99_Utility/Debug/Imgui/LevelEditor.h`の`SetOnLevelChanged()`
  (`std::function`をコールバックとして保持し、確定時に呼ぶ既存パターン)。
  今回のフォーカス要求もこれと同じ形のコールバックにする。
- `ImGui::GetIO().WantTextInput`: テキスト入力ウィジェット(InputText等)に
  フォーカスがある間だけtrueになるフラグ。誤ってテキスト編集中に
  Delete/Ctrl+Dが暴発しないようにするためのガードに使う
  (`WantCaptureMouse`と混同しないこと。あちらはマウス用でギズモの
  既存ガードに使われている別物)。

## Required Behavior

### 1. Layoutショートカット(`MainScene.cpp`)

- `Ctrl+1`でDefaultプリセット、`Ctrl+2`でGameプリセットを適用する
  (`ApplyLayoutPreset()`を呼ぶだけでよい)。
- `ImGui::MenuItem("Default", "Ctrl+1", ...)`のように第2引数へ表示用の
  ショートカット文字列を渡す(実際のキー処理とは別に、メニュー上の見た目のみ)。
- `ImGui::GetIO().WantTextInput`がtrueの間はショートカットを発火させない
  (ImGuiのテキスト入力中に数字キーを奪わないため)。

### 2. Level Editorのキーボードショートカット(`LevelEditor.cpp`)

- 既存の「削除」ボタンの処理を`void DeleteSelected();`という新規private関数へ
  切り出し、Object/Primitive/EnemySpawnの3パターンを`m_SelectedType`で分岐する
  形にまとめる(既存のerase処理をそのまま移すだけ。ロジック変更は不要)。
- 同様に「複製」ボタンの処理を`void DuplicateSelected();`へ切り出す。
- 既存の3箇所の「削除」「複製」ボタンは、切り出した関数を呼ぶように書き換える
  (見た目・動作は変えない)。
- `Draw()`の先頭(既存の`UpdateGizmo()`呼び出し付近)で、`m_bOpen`がtrueかつ
  `!ImGui::GetIO().WantTextInput`の場合に限り:
  - `Delete`キー押下(`Input::IsKeyDown`相当。Phase 2のギズモ実装で使った
    マウスボタン入力と同じAPI系統を確認して使うこと)で`DeleteSelected()`を呼ぶ。
  - `Ctrl+D`押下で`DuplicateSelected()`を呼ぶ(Ctrl押下は`GetAsyncKeyState(VK_CONTROL)`
    でよい。DebugCamera.cppのShift判定と同じパターン)。
  - 何も選択されていない(`m_SelectedType == eSelectedType::None`)場合は
    どちらも何もしない(既存関数側でガードすること)。

### 3. カメラフォーカス機能(`LevelEditor.h/.cpp` + `DebugCamera.h/.cpp` +
    `MainScene.cpp`)

- `LevelEditor`に`void SetOnFocusRequested(std::function<void(const DirectX::XMFLOAT3&)> Callback);`
  を追加する(`SetOnLevelChanged`と同じ形のコールバック保持パターン)。
- `Draw()`内で`F`キー押下(同じくWantTextInputガード込み)かつ選択中アイテムが
  ある場合、`GetSelectedPosition()`(既存関数)で座標を取得し、コールバックへ
  渡して呼ぶ。
- `DebugCamera`に`void FocusOn(const DirectX::XMFLOAT3& Target) noexcept;`を
  追加する。実装: 現在のカメラの向き(`GetForward()`)を保ったまま、
  `Target`から一定距離(`FOCUS_DISTANCE = 8.0f`など。ファイル内の他の定数と
  同じ`namespace { constexpr float ... }`にまとめること)だけ後退した位置へ
  `SetPosition()`し、`SetLook(Target)`、最後に`UpdateViewProjection()`を呼ぶ
  (`Update()`内の末尾と同じ順序)。
- `MainScene::Create()`内、既存の`m_upLevelEditor->SetOnLevelChanged(...)`の
  近くに`m_upLevelEditor->SetOnFocusRequested([this](const DirectX::XMFLOAT3& Target) { if (m_pDebugCamera) { m_pDebugCamera->FocusOn(Target); } });`
  を追加する(`m_pDebugCamera`は既存メンバ)。

## Non Goals

- Level EditorのHierarchy/Inspectorパネル分割(別タスク)。
- Game View(ThirdPersonCamera)側のフォーカス機能(今回はScene View用の
  DebugCameraのみ対象)。
- Undo/Redo機能。
- 複数選択・範囲削除。

## Acceptance Criteria

- メインメニューの「Layout」で`Ctrl+1`/`Ctrl+2`が表示され、実際に押すと
  プリセットが切り替わる。
- Level Editorで何か選択した状態で`Delete`キーを押すと削除され、`Ctrl+D`で
  複製される(既存のボタンでも引き続き同じ動作ができる)。
- 選択中に`F`キーを押すと、Scene View(DebugCamera)の視点が選択中オブジェクトへ
  向く。
- 他のImGuiパネルでテキスト入力中(InputTextにフォーカスがある間)は、これらの
  ショートカットが誤発火しない。
- 既存の全機能(移動ギズモ、保存/読込、プリミティブ配置、Game View/Scene View
  同時描画)が壊れていない。
- Debug|x64ビルド 0警告0エラー。

## Priority

MEDIUM(UX改善要望)

## Scope

- `SourceCode/00_Game/00_Scene/10_Main/MainScene.cpp`
- `SourceCode/99_Utility/Debug/Imgui/LevelEditor.h/.cpp`
- `SourceCode/00_Game/30_Camera/30_Debug/DebugCamera.h/.cpp`
- 上記以外のファイルは変更しないこと。

## Known Constraints

- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 着手前に`git status`で現在の作業ツリーに未コミット変更がないか確認すること。
- このタスクはLead Developer(Claude Code)からの直接依頼であり、
  `.ai-project/`配下のProduction Loop・`next_feature.md`・Director承認
  ワークフローとは完全に無関係です。着手前や作業中に`production_loop.py`を
  実行して`WAITING_DIRECTOR`等のゲートを理由に停止しないでください。
