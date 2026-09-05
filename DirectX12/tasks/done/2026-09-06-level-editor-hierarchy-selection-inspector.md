# Current Task — Level Editorへのシーンヒエラルキー・選択・Inspector導入(Phase 1)

## Goal

`LevelEditor`(`SourceCode/99_Utility/Debug/Imgui/LevelEditor.h/.cpp`)を、
「種類ごとに別々の編集UIが並ぶ」形から「一覧(ヒエラルキー)で選び、Inspectorで
編集する」という統合エディター的な操作フローへ再構成する。

## Why Now

ユーザー要望。直近追加したプリミティブ配置機能(コミット9eebe19)を含め、現状の
LevelEditorはUnity/Unreal的な統合エンジンの操作感になっておらず、「シーン全体を
見渡す一覧が無い」「各要素の編集UIがバラバラ」という指摘があった。これはPhase 1で、
3Dビューポート上のギズモ(移動/回転ハンドル)はPhase 2として別タスクで扱う
(ギズモは「今何が選択されているか」を前提にするため、Phase 1が前提条件になる)。

## Required Behavior

### 1. 選択状態の導入

`LevelEditor`に選択状態を表す以下のメンバを追加する(大きな共通基底クラスは
新設しない。既存の`m_Objects`/`m_Primitives`/`m_EnemySpawns`という別々の
`std::vector`構造をそのまま活かし、「どの種類の何番目か」で選択を表す軽量な方式にする):

```cpp
enum class eSelectedType
{
    None,
    Object,       // m_Objects[index]
    Primitive,    // m_Primitives[index]
    EnemySpawn,   // m_EnemySpawns[index]
    PlayerSpawn,  // インデックス不要(単一).
    BossSpawn,    // インデックス不要(単一).
};

eSelectedType m_SelectedType = eSelectedType::None;
size_t        m_SelectedIndex = 0; // Object/Primitive/EnemySpawn選択時のみ有効.
```

レベル再読込・新規作成時、および選択中の要素が削除された場合は
`m_SelectedType = eSelectedType::None`へ戻すこと(存在しないインデックスを
指したままにしない)。

### 2. シーンヒエラルキーパネル

`LevelEditor::Draw()`内に、既存の各種編集パネルとは別に「Hierarchy」セクション
(`ImGui::CollapsingHeader`等)を新設し、以下を種類ごとにグループ分けして
一覧表示する:

- Objects: `m_Objects`の各要素(表示名は`MstcFile`)
- Primitives: `m_Primitives`の各要素(表示名は`Shape`名+インデックス。
  例:"Box #0")
- EnemySpawns: `m_EnemySpawns`の各要素(表示名は`InstanceName`が空でなければ
  それ、空なら`DefinitionId`)
- Player Spawn / Boss Spawn: 単一項目としてそれぞれ1行

各行を`ImGui::Selectable()`等でクリックすると、その要素が選択される
(`m_SelectedType`/`m_SelectedIndex`を更新する)。現在選択中の行はハイライト表示する
(`ImGuiSelectableFlags`や`ImGui::IsItemActive`等、既存のImGui利用パターンに倣う)。

### 3. Inspectorパネル

既存の各編集パネル(Objects一覧内のPosition/RotationDeg/Scale入力、Primitives
一覧内のShape/Position/RotationDeg/Scale/Color/HasCollision入力等)を、
「一覧の各要素を展開して編集する」現在の方式から、**「Hierarchyで選んだ1件だけを
Inspectorセクションに表示して編集する」方式へ置き換える**。

- 既存の`ImGuiManager::Input`/`ImGuiManager::Tweak`/`ImGui::Combo`/
  `ImGui::ColorEdit4`/`ImGui::Checkbox`等のウィジェット呼び出し自体は流用してよい
  (作り直す必要はない)。あくまで「表示条件」を変える(Hierarchyで選んだものだけを
  Inspectorセクションに出す)のが主眼。
- `m_SelectedType`に応じて、Inspectorセクションの中身を出し分ける
  (`switch`文等で`Object`/`Primitive`/`EnemySpawn`/`PlayerSpawn`/`BossSpawn`ごとに
  対応する編集UIを表示する)。
- 複製・削除ボタンは、Hierarchy側(選択中の行の右クリックメニュー、または
  Inspector上部のボタン)に用意する。既存の各要素にあった「複製」「削除」ボタンの
  機能自体は失わないこと。

## Non Goals

- 3Dビューポート上のギズモ(移動/回転/拡縮ハンドル)本体 — Phase 2として別タスク。
- Level Editor以外のツール(Combat Tuning Editor、Particle Editor等)への同様の
  再構成 — 今回はLevel Editor単体のみ。
- 複数選択(マルチセレクト) — 単一選択のみで良い。
- Hierarchy上でのドラッグ&ドロップによる並び替え・親子関係 — 対象外
  (このプロジェクトのレベルデータに階層構造は無い。フラットな一覧で良い)。
- 既存の`.mstc`オブジェクト配置・プリミティブ配置・敵スポーンの実際の描画/
  当たり判定ロジック自体は変更しない(UI・操作フローの再構成のみ)。
- 保存/読込(`LoadSelected()`/`SaveSelected()`)のJSON入出力ロジック自体は
  変更しない(引き続き`m_Objects`/`m_Primitives`/`m_EnemySpawns`をそのまま
  シリアライズする)。

## Acceptance Criteria

- LevelEditorを開くと、Hierarchyセクションにレベル内の全要素(Objects/
  Primitives/EnemySpawns/Player Spawn/Boss Spawn)が種類ごとに分かれて
  一覧表示される。
- Hierarchyの1項目をクリックすると選択状態になり、Inspectorセクションに
  その項目のプロパティが表示され、編集すると実際に値が変わる(保存すれば
  JSONに反映される)。
- 選択中の項目を削除しても(または新規レベル読込で一覧が変わっても)
  クラッシュしたり存在しないインデックスを指したままにならない。
- 複製・削除の機能が引き続き使える。
- 既存の保存/読込・レンダリング・コリジョン挙動は壊れていない
  (直近のプリミティブ配置機能・コリジョンを含む)。
- Debug|x64ビルド 0警告0エラー。

## Priority

HIGH(ユーザー直接依頼)

## Scope

- 主に: `SourceCode/99_Utility/Debug/Imgui/LevelEditor.h/.cpp`
- 上記以外のファイルは変更しないこと(LevelData.h等のデータ構造・
  MainSceneとの連携部分は変更不要なはず)。

## Known Constraints

- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 着手前に`git status`で未コミット変更がないか確認すること。
- 既存の`IMGUI_JP`マクロ・`ImGuiManager::Input`/`Tweak`等、このファイル内で
  既に使われているパターンを踏襲すること(新しいUIコンポーネントの作法を
  発明しないこと)。
