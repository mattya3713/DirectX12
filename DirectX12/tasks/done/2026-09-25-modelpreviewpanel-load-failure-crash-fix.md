# Current Task — ModelPreviewPanelがモデル読込失敗時にハード停止するのを修正

## Goal

`AnimationTuningScene`へ切り替えると、`ModelPreviewPanel`のコンストラクタが
最初に見つかったモデル(`Data\Model\mmdl\mskin`配下の`.mskn`を走査して最初の
1件)を無条件で読み込もうとする。そのモデルがスキン/ボーン情報を持たない
(例: `Cube.mskn`のような非キャラクターモデル)場合、`MmdlActor`のコンストラクタが
`std::runtime_error`を投げ、`ModelPreviewPanel::LoadModel()`のcatch節にある
`_ASSERT_EXPR(false, ...)`が実行されてハード停止する(ユーザーには「シーン切替
直後にクラッシュする」ように見える)。読込失敗時はログを出すだけに留め、
アプリを止めないようにする。

## Why Now

ユーザーが実機のVisual Studioデバッガーで再現・報告。コールスタックで
`ModelPreviewPanel::LoadModel`のcatch節内で停止していることを確認済み
(`AnimationTuningScene::Create()`→`ModelPreviewPanel`コンストラクタ→
`LoadModel(0)`→例外→catch節)。

## 原因(調査済み)

- `SourceCode/99_Utility/Debug/Imgui/ModelPreviewPanel.cpp`64〜95行目
  `LoadModel(int Index)`: `m_ModelList[Index]`(`ScanModels()`が
  `Data\Model\mmdl\mskin`配下を再帰的に走査して集めた`.mskn`ファイル一覧)を
  無条件に`MmdlActor`として読み込もうとする。
- `Data\Model\mmdl\mskin`配下には現在`boss.mskn`/`Cube.mskn`/`player.mskn`の
  3ファイルが存在する。`Cube.mskn`はプリミティブ/簡易テスト用と思われ、
  キャラクター用のボーン・スキン情報を持たない可能性が高い。
- `SourceCode/10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlResource.cpp`45行目
  付近: `if (mskn.Vertices.empty() || mskn.Indices.empty() || mskn.Bones.empty() || mskn.Submeshes.empty())`
  の場合`std::runtime_error("MSKNのメッシュ構成が空です: ...")`を投げる
  (ボーン無しモデルはここで弾かれる)。
- `ModelPreviewPanel::LoadModel()`90〜94行目:
  ```cpp
  catch (const std::runtime_error& Msg) {
      // エラーメッセージを表示(未捕捉のまま伝播させてabortするのを防ぐ).
      std::wstring w_str = MyString::StringToWString(Msg.what());
      _ASSERT_EXPR(false, w_str.c_str());
  }
  ```
  `_ASSERT_EXPR(false, ...)`はDebugビルドで確実に実行を止める(デバッガー
  接続時はブレークする)。「未捕捉のままabortするのを防ぐ」という意図は
  正しいが、実際には「止める」という点では変わらず、モデル1件の読込失敗
  程度でアプリ全体(シーン切替)が止まってしまう。

## Required Behavior

`ModelPreviewPanel::LoadModel()`のcatch節を、ハード停止ではなく
「ログに出して読込を諦める(`m_upActor`は未設定のまま)」形に変更する:

```cpp
catch (const std::runtime_error& Msg) {
    // 読込失敗はログに残すだけに留める(1モデルの読込失敗でアプリ全体を
    // 止めないため. m_upActorは呼び出し元の関数冒頭でreset済みなので
    // 未設定のまま=プレビュー無しの状態になる).
    if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
        p_debug_log->LogError("ModelPreviewPanel: モデル読込に失敗しました: " + std::string(Msg.what()));
    }
    m_SelectedDisplayName.clear();
}
```

(`DebugLog`は`SourceCode/99_Utility/Debug/Log/DebugLog.h`の既存クラス。
`LogError(const std::string&)`を使う。`ServiceLocator::Get<DebugLog>()`が
`nullptr`を返す可能性があるのでnullチェックすること。既存コードの他の
箇所(`XActor.cpp`のログ出力等)と同じ形のnullガードパターンを踏襲する)。

`m_SelectedDisplayName`をクリアする理由: 読込に失敗したのにドロップダウン等の
選択表示が古い/読込前の値のまま残らないようにするため
(既存の`m_SelectedDisplayName`フィールドをそのまま使う。無ければこの行は省略してよい)。

## Non Goals

- `Cube.mskn`等、ボーン/スキン情報を持たないモデルファイル自体の修正・削除
  (データの問題であり、今回はコード側の堅牢化のみ対応する)。
- `ScanModels()`が「プレビュー可能なモデルだけを事前にフィルタする」
  機能の追加(呼び出し時に読込を試して失敗したら諦める、という今の設計は
  維持する。フィルタ機構の新設は対象外)。
- 読込失敗時に次のモデルへ自動フォールバックする機能(対象外。単に
  「何も読み込まれていない」状態で構わない)。

## Acceptance Criteria

- 「Scene」パネルから`AnimationTuning`へ切り替えても、最初に見つかった
  モデルの読込に失敗する状況(例: `Cube.mskn`が最初に見つかる場合)で
  アプリが停止しない。
- 読込に失敗した場合、Consoleパネル(`DebugLog`経由)にエラーメッセージが
  表示される。
- 読込に成功するモデル(`boss.mskn`/`player.mskn`)は引き続き正常にプレビュー
  できる。
- 既存の全機能(通常のMainSceneプレイ、Level Editor等)が壊れていない。
- Debug|x64ビルド 0警告0エラー。

## Priority

CRITICAL(シーン切替が実質使えなくなる重大バグの続き)

## Scope

- `SourceCode/99_Utility/Debug/Imgui/ModelPreviewPanel.cpp`のみ。
- 他ファイルは変更しないこと。

## Known Constraints

- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 着手前に`git status`で現在の作業ツリーに未コミット変更がないか確認すること。
- このタスクはLead Developer(Claude Code)からの直接依頼であり、
  `.ai-project/`配下のProduction Loop・`next_feature.md`・Director承認
  ワークフローとは完全に無関係です。着手前や作業中に`production_loop.py`を
  実行して`WAITING_DIRECTOR`等のゲートを理由に停止しないでください。
