# Current Task — キーボードショートカットをGUI上に表示する

## Goal

前タスクで追加したキーボードショートカット(Layout切替のCtrl+1/Ctrl+2、
Level Editorの削除/複製/フォーカス)が、コード内にしか存在せず画面上のどこにも
表示されていない。ユーザーから「開発画面内にGUIとして表示してね、そんなに
ショートカットあるなら、せめてカーソル合わせたら表示」という指摘を受けた。
最低限マウスホバーでツールチップ表示し、可能な範囲で常時見えるヒントも出す。

## Why Now

ユーザー直接指摘。ショートカットを追加しても発見可能性(discoverability)が
無ければ実用上使われない、という妥当な指摘。

## 前提知識(着手前に読むこと)

- `SourceCode/00_Game/00_Scene/10_Main/MainScene.cpp`の668〜672行目付近:
  `ImGui::MenuItem("Default", "Ctrl+1", ...)`のように、`MenuItem`の第2引数へ
  ショートカット文字列を渡す形は**既に実装済み**(Layoutメニューを開けば
  Ctrl+1/Ctrl+2は見える状態。今回はここは変更不要)。
- `SourceCode/99_Utility/Debug/Imgui/LevelEditor.cpp`の`DrawInspectorPanel()`
  (直近のコミットで新設した関数)。Object/Primitive/EnemySpawnそれぞれの
  ブロックに「複製」「削除」ボタンが1組ずつ、計3箇所ある(`DuplicateSelected()`/
  `DeleteSelected()`を呼ぶだけの単純なボタン)。フォーカス(`F`キー)には
  対応するボタンが無い(純粋なキー操作のみ)。
- `ImGui::IsItemHovered()`+`ImGui::SetTooltip("...")`: 直前に描画した
  ウィジェットの上にカーソルがある間だけツールチップを出す標準的なImGuiの
  パターン(このプロジェクトでの使用例が無ければ、ImGui公式の標準APIを
  そのまま使ってよい)。

## Required Behavior

### 1. 複製/削除ボタンへツールチップを追加

`DrawInspectorPanel()`内の3箇所(Object/Primitive/EnemySpawn)それぞれの
「複製」ボタン・「削除」ボタンの直後に、ホバー時のツールチップを追加する:

```cpp
if (ImGui::Button(IMGUI_JP("複製"))) { DuplicateSelected(); }
if (ImGui::IsItemHovered()) { ImGui::SetTooltip("Ctrl+D"); }
ImGui::SameLine();
if (ImGui::Button(IMGUI_JP("削除"))) { DeleteSelected(); }
if (ImGui::IsItemHovered()) { ImGui::SetTooltip("Delete"); }
```

(3箇所とも同じ形で追加する。既存のコードが3箇所とも同じ構造を繰り返す
スタイルのため、今回もそれに合わせる。無理に共通化しなくてよい)。

### 2. 常時見えるショートカット一覧ヒント

`DrawInspectorPanel()`の`ImGui::Begin(...)`直後、コンテンツの最初に、
薄い色の常時表示テキストで現在使えるショートカット一覧を出す:

```cpp
ImGui::TextDisabled(IMGUI_JP("ショートカット: Delete=削除  Ctrl+D=複製  F=カメラフォーカス"));
ImGui::Separator();
```

(`ImGui::TextDisabled`はグレーアウトした目立たない見た目になる標準API。
邪魔にならない程度の存在感で常時表示するのが狙い)。

### 3. Layoutメニューのショートカット表示は現状維持

前タスクで既に`MenuItem`の第2引数にCtrl+1/Ctrl+2を表示済みのため、
追加対応は不要(確認のみでよい)。

## Non Goals

- ツールチップの表示スタイル・アイコン化等の見た目の作り込み。
- Level HierarchyパネルへのショートカットGUI表示(該当するショートカットが
  無いため対象外)。
- ショートカットキー自体の変更・追加。

## Acceptance Criteria

- Level Inspectorパネルの「複製」「削除」ボタンにマウスカーソルを乗せると、
  それぞれ「Ctrl+D」「Delete」というツールチップが表示される。
- Level Inspectorパネルを開くと、常時「ショートカット: Delete=削除
  Ctrl+D=複製 F=カメラフォーカス」という薄いグレーのヒントが見える。
- 既存の機能(削除・複製・フォーカス・保存/読込等)の動作は変わらない。
- Debug|x64ビルド 0警告0エラー。

## Priority

MEDIUM(UXフィードバック直接対応)

## Scope

- `SourceCode/99_Utility/Debug/Imgui/LevelEditor.cpp`のみ。
- 他ファイルは変更しないこと。

## Known Constraints

- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 着手前に`git status`で現在の作業ツリーに未コミット変更がないか確認すること。
- このタスクはLead Developer(Claude Code)からの直接依頼であり、
  `.ai-project/`配下のProduction Loop・`next_feature.md`・Director承認
  ワークフローとは完全に無関係です。着手前や作業中に`production_loop.py`を
  実行して`WAITING_DIRECTOR`等のゲートを理由に停止しないでください。
