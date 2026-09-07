# Current Task — レイアウトプリセット切替(Default/Game)機能の追加

## Goal

Window menu横に「Layout」メニューを追加し、Unity/Unreal風の**レイアウトプリセット
切替**を実装する。選ぶと各パネルの表示/非表示(`OpenRef()`)が一括で切り替わる。

最初は2つのプリセットでよい:

- **Default**: 現在の既定状態(全パネル表示。統合エンジンとしてのフル編集画面)。
- **Game**: Game View以外の全パネルを非表示にし、ほぼゲーム画面のみのクリーンな
  見た目にする(プレイテストに集中したい時用)。

## Why Now

ユーザー要望:「常に表示する必要はなくない?」→「複数のレイアウトプリセットから
選択」したい、という具体的な回答を得た(Unity右上のLayoutドロップダウンに近い
イメージ)。直前のドッキングバグ修正で全パネルが正しく表示されるようになった
ことで、今度は「常に全部出ている」こと自体が煩わしいという新しい要望。

## 前提知識(着手前に読むこと)

- `SourceCode/00_Game/00_Scene/10_Main/MainScene.cpp`の631〜663行目付近:
  `ImGui::BeginMainMenuBar()`→`"Window"`メニュー。既存の全パネルの
  `OpenRef()`呼び出し一覧がここにまとまっている(Profiler/Console/Game View/
  Scene View/Combat Tuning/Combat Debug HUD/Level Editor/Sound Event Editor/
  Particle Editor/Cut Scene Editor)。
- 各パネルクラスの`static bool& OpenRef() noexcept`(または非static。クラスに
  よって実装が異なるので個別に確認すること): `Profiler::Instance().OpenRef()`、
  `DebugConsole::OpenRef()`、`GameView::OpenRef()`、`EditorSceneView::OpenRef()`、
  `m_upCombatTuningEditor->OpenRef()`、`CombatDebugHud::OpenRef()`、
  `m_upLevelEditor->OpenRef()`、`m_upSoundEventEditor->OpenRef()`、
  `m_upParticleEditor->OpenRef()`、`m_upCutSceneEditor->OpenRef()`。
- `SourceCode/99_Utility/Debug/Imgui/DebugDockSpace.cpp`: 各パネルの初期ドック
  配置(今回変更不要。パネルの表示/非表示を切り替えるだけで、非表示にした
  パネルのドック位置情報はImGui側が保持するため、再表示すれば元の位置に戻る)。

## Required Behavior

1. `MainScene.cpp`の`"Window"`メニューと同じ`ImGui::BeginMainMenuBar()`ブロック内に、
   隣接する形で`"Layout"`という新規メニューを追加する
   (`ImGui::BeginMenu(IMGUI_JP("Layout"))`)。
2. メニュー内に`MenuItem("Default")`と`MenuItem("Game")`を置き、クリックされたら
   対応するプリセットを適用する(ラジオボタン的に、現在どちらが選択中かを
   `ImGui::MenuItem`の第3引数(selected)で示せるとなお良いが必須ではない)。
3. プリセット適用ロジックは`MainScene`内のprivateメンバ関数
   `void ApplyLayoutPreset(int PresetIndex)`(または適当な`enum class`)として実装し、
   上記の全`OpenRef()`をまとめて設定する:
   - **Default**: Profiler=true, Console=true, GameView=true, EditorSceneView=true,
     CombatTuningEditor=true, CombatDebugHud=false(既存の既定値通り),
     LevelEditor=true, SoundEventEditor=true, ParticleEditor=true,
     CutSceneEditor=true。
   - **Game**: GameView=trueのみ。それ以外(Profiler/Console/EditorSceneView/
     CombatTuningEditor/CombatDebugHud/LevelEditor/SoundEventEditor/
     ParticleEditor/CutSceneEditor)は全てfalse。
4. 各パネルへのポインタ(`m_upCombatTuningEditor`等)がnullptrの場合は
   そのパネルの切替をスキップすること(既存のWindowメニューの
   `if (m_upXxx) { ... }`パターンと同じ防御を踏襲する)。

## Non Goals

- 3つ目以降のプリセット(Debug専用等)は今回対象外。列挙体/switch文で
  拡張しやすい形にしておけば十分(将来追加しやすければそれでよい)。
- 現在選択中のプリセットをJSON等へ永続化する仕組みは対象外
  (パネルの開閉状態自体は既存の`imgui.rul`が保存するので、次回起動時は
  最後に選んだプリセット相当の開閉状態がある程度引き継がれる)。
- ドックレイアウト自体(パネルの配置位置)の変更は対象外。表示/非表示の
  切替のみ。
- AnimationTuningScene側の独自パネル(Model Select/Animation Editor等)は
  対象外(MainSceneの"Window"メニューに無いため、今回のプリセットの対象にしない)。

## Acceptance Criteria

- メインメニューバーに「Layout」メニューが追加され、「Default」「Game」の
  2項目が選べる。
- 「Game」を選ぶと、Game View以外の全パネルが非表示になり、ゲーム画面主体の
  すっきりした見た目になる。
- 「Default」を選ぶと、元の全パネル表示状態に戻る。
- 既存の「Window」メニューでの個別パネル開閉は引き続き問題なく動作する
  (プリセット適用後も、個別に開き直す/閉じることができる)。
- Debug|x64ビルド 0警告0エラー。

## Priority

MEDIUM(UX改善要望。直前のドッキング修正の続き)

## Scope

- `SourceCode/00_Game/00_Scene/10_Main/MainScene.cpp`(および必要なら`.h`に
  private関数宣言を追加)のみ。他ファイルは変更しないこと
  (各パネルの`OpenRef()`は既に公開APIとして存在するため、新規メソッド追加は
  不要なはず)。

## Known Constraints

- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 着手前に`git status`で現在の作業ツリーに未コミット変更がないか確認すること。
- このタスクはLead Developer(Claude Code)からの直接依頼であり、
  `.ai-project/`配下のProduction Loop・`next_feature.md`・Director承認
  ワークフローとは完全に無関係です。着手前や作業中に`production_loop.py`を
  実行して`WAITING_DIRECTOR`等のゲートを理由に停止しないでください。
