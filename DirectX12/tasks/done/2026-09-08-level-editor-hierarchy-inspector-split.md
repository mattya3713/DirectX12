# Current Task — Level EditorをHierarchy/Inspectorの2ウィンドウへ分割

## Goal

現在1つの「Level Editor」ウィンドウ内に縦積みになっている「Hierarchy」
(ファイル選択・保存・階層一覧・追加ボタン・JSON検証)と「Inspector」
(選択中アイテムのプロパティ編集)を、Unity同様に**2つの独立したドッキング可能な
ImGuiウィンドウ**へ分割する。左右に並べて同時に広く見られるようにするのが目的。

## Why Now

ユーザー要望:「操作感や効率を考えてUIを作って」に対する3項目のうちの1つ
(パネル配置・見た目全般)。「Level EditorのHierarchy/Inspectorを別ウィンドウに
分割しますか?」に対し「分割する(Unity風の見た目優先)」と明示的に回答済み。

## 前提知識(着手前に読むこと)

- `SourceCode/99_Utility/Debug/Imgui/LevelEditor.cpp`の`Draw()`
  (382〜611行目)。現在の構成は上から順に:
  1. ファイル選択・再読込・上書き保存・新規保存(401〜446行目)
  2. `Hierarchy`という名前の`CollapsingHeader`(Objects/Primitives/EnemySpawns/
     Player Spawn/Boss Spawnの一覧。449〜494行目)
  3. `Inspector`という名前の`CollapsingHeader`(選択中アイテムの編集。
     496〜566行目)
  4. オブジェクト/敵スポーン/プリミティブの追加ボタン(568〜583行目)
  5. JSON検証(lint)結果表示(585〜608行目)
  これら5つを「Level Hierarchy」ウィンドウ(1,2,4,5)と「Level Inspector」
  ウィンドウ(3のみ)の2つへ分ける。
- `SourceCode/99_Utility/Debug/Imgui/DebugDockSpace.cpp`の55〜56行目付近:
  `ImGui::DockBuilderDockWindow("Level Editor", left);`が初期ドック位置を
  決めている(初回起動時のみ有効。ユーザーが既に`imgui.rul`を持っている場合は
  この初回配置は効かないが、コードとしては正しく更新しておくこと)。
- `SourceCode/00_Game/00_Scene/10_Main/MainScene.cpp`の650行目付近:
  Windowメニューの`if (m_upLevelEditor) { ImGui::MenuItem("Level Editor", nullptr, &m_upLevelEditor->OpenRef()); }`。
  今回はメニュー項目数を増やさない(下記参照)。

## Required Behavior

1. `LevelEditor::Draw()`を以下のように再構成する:
   - 冒頭の`if (!m_bOpen) { return; }`・`UpdateGizmo()`・キーボード
     ショートカット処理(削除/複製/フォーカス)はそのまま`Draw()`に残す
     (1回だけ実行すればよい処理のため)。
   - 続けて`DrawHierarchyPanel();`と`DrawInspectorPanel();`という2つの
     新規private関数を呼ぶ。
2. `void LevelEditor::DrawHierarchyPanel()`を新設し、以下を移す:
   - `ImGui::SetNextWindowPos/SetNextWindowSize`(初期位置・サイズは
     現状の値を踏襲するか、左右に並ぶことを想定して適宜調整してよい)。
   - `if (!ImGui::Begin(IMGUI_JP("Level Hierarchy"), &m_bOpen)) { ImGui::End(); return; }`
     (**`&m_bOpen`を両ウィンドウで共有すること**。片方を閉じたらもう片方も
     連動して閉じる、既存のWindowメニューの1項目のままにするための意図的な
     設計)。
   - 現在の「ファイル選択・保存」ブロック(401〜446行目相当)。
   - 現在の`Hierarchy`の`CollapsingHeader`の中身(449〜494行目相当。
     `CollapsingHeader`自体は残しても外してもよいが、独立ウィンドウに
     なるため外して常時展開でも構わない)。
   - 現在の「追加ボタン」ブロック(568〜583行目相当)。
   - 現在の「JSON検証」ブロック(585〜608行目相当)。
   - 最後に`ImGui::End();`。
3. `void LevelEditor::DrawInspectorPanel()`を新設し、以下を移す:
   - 同様に`SetNextWindowPos/SetNextWindowSize`+
     `ImGui::Begin(IMGUI_JP("Level Inspector"), &m_bOpen)`(`m_bOpen`を
     Hierarchy側と共有)。
   - 現在の`Inspector`の`CollapsingHeader`の中身(496〜566行目相当。
     `CollapsingHeader`は外してよい)。
   - 最後に`ImGui::End();`。
4. `DebugDockSpace.cpp`の`ImGui::DockBuilderDockWindow("Level Editor", left);`を
   `ImGui::DockBuilderDockWindow("Level Hierarchy", left);`に置き換え、
   直後に`ImGui::DockBuilderDockWindow("Level Inspector", right_top);`を
   追加する(Animation Editor/combat_tuning.titleと同じ枠にタブとして
   同居させる。厳密な配置はユーザーが後で手動調整できるので、明確に
   分離されたドック位置であればこの通りでなくても良い)。
5. `MainScene.cpp`のWindowメニュー内、`"Level Editor"`という1つの
   `MenuItem`はそのまま**1つだけ**残す(名前を"Level Hierarchy"等に変更しても
   よいが、項目を2つに増やさないこと。`OpenRef()`が両ウィンドウの
   `m_bOpen`を指しているため、既存の1項目のままで両方の表示/非表示を
   制御できる)。

## Non Goals

- Hierarchy/Inspectorを個別に開閉できるようにすること(今回は共通の
  `m_bOpen`のまま。要望されていない)。
- ドック位置の細かい調整・保存済み`imgui.rul`のマイグレーション。
- Hierarchy/Inspector以外のUI変更(ギズモ・保存フォーマット・キーボード
  ショートカット等は前タスクで完了済みのため対象外)。

## Acceptance Criteria

- 起動すると「Level Hierarchy」と「Level Inspector」という2つの独立した
  ウィンドウが表示され、それぞれ個別にドッキング・移動・リサイズできる。
- Hierarchyで何か選択すると、Inspector側に選択内容が反映される(既存の
  `m_SelectedType`/`m_SelectedIndex`をそのまま使うため、選択・編集・
  削除・複製・移動ギズモ・キーボードショートカットの動作は一切変わらない)。
- Windowメニューの項目数は増えない(1項目のまま両方の表示/非表示を
  制御する)。
- 既存の全機能(保存/読込・JSON検証・オブジェクト追加・移動ギズモ・
  削除/複製/フォーカスのキーボードショートカット)が壊れていない。
- Debug|x64ビルド 0警告0エラー。

## Priority

MEDIUM(UX改善要望の最終項目)

## Scope

- `SourceCode/99_Utility/Debug/Imgui/LevelEditor.h/.cpp`
- `SourceCode/99_Utility/Debug/Imgui/DebugDockSpace.cpp`
- `SourceCode/00_Game/00_Scene/10_Main/MainScene.cpp`(Windowメニューの
  ラベル文字列を変更する場合のみ。項目数・`OpenRef()`の参照先は変えない)
- 上記以外のファイルは変更しないこと。

## Known Constraints

- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 着手前に`git status`で現在の作業ツリーに未コミット変更がないか確認すること。
- `m_SelectedType`/`m_SelectedIndex`等の選択状態を保持するメンバ変数は一切
  変更しないこと(Hierarchy/Inspector間で共有される既存の状態そのまま)。
- このタスクはLead Developer(Claude Code)からの直接依頼であり、
  `.ai-project/`配下のProduction Loop・`next_feature.md`・Director承認
  ワークフローとは完全に無関係です。着手前や作業中に`production_loop.py`を
  実行して`WAITING_DIRECTOR`等のゲートを理由に停止しないでください。
