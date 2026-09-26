# Current Task — Idle(待機)状態の完全静止をやわらげる呼吸揺れの追加

## Goal

`PlayerState::Idle`は、待機用のアニメーションクリップがモデルデータに
存在しないため、`SetCurrentFrame()`で現在フレームに完全固定している
(意図的な既存の仕様。コード内コメント参照)。この結果、プレイヤーが
立ち止まるたびに1ピクセルも動かない完全な静止画になり、ユーザーからは
「アニメーションが固まっている」ように見えてしまっている。

正式な待機アニメーションを用意する(素材追加)には別途調査・作業が必要
(調査済み: 旧閃斬・現行いずれの`player.X`にも本物のIdleクリップは
存在しないことを確認済み)。今回はそれを待たず、コード側でごく小さな
「呼吸のような上下の揺れ」をプレイヤーのY座標へ加えることで、完全な
静止状態を避ける。

## Why Now

ユーザーが実機の画面録画(2本)で、待機中に指1本分も動かず完全に
静止し続けていることを確認・報告した。

## Required Behavior

`SourceCode/00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/00_Idle/Idle.h`
に以下のprivateメンバーを追加する:

```cpp
float m_ElapsedTime = 0.0f;      // Idle突入からの経過時間(秒).
float m_PreviousBobOffset = 0.0f; // 直前フレームで加えたY方向の揺れ量(差分計算用).
```

`Idle.cpp`に以下を追加する:

1. ファイル冒頭の無名namespaceに揺れの見た目を決める定数を追加する:
   ```cpp
   constexpr float IDLE_BOB_AMPLITUDE = 0.02f; // 呼吸揺れの振幅(ワールド単位. ごく小さく).
   constexpr float IDLE_BOB_SPEED     = 2.0f;  // 呼吸揺れの角速度(ラジアン/秒. 1周期は2π/2.0秒程度).
   ```
   (`#include <cmath>`が必要な場合は追加すること).

2. `Idle::Enter()`の末尾で`m_ElapsedTime = 0.0f;`と`m_PreviousBobOffset = 0.0f;`を
   リセットする(前回Idleに入った時の位相を持ち越さないため。既に他のフィールドを
   リセットしているのと同じ考え方).

3. `Idle::Update()`の**先頭**(`TryStartCombatAction()`より前)に以下を追加する:
   ```cpp
   m_ElapsedTime += GameTime::GetDeltaTime();
   const float bob_offset = std::sin(m_ElapsedTime * IDLE_BOB_SPEED) * IDLE_BOB_AMPLITUDE;
   GetPlayer()->AddPosition({ 0.0f, bob_offset - m_PreviousBobOffset, 0.0f });
   m_PreviousBobOffset = bob_offset;
   ```
   (`#include "00_Game/00_GameLoop/Time/Time.h"`が必要ならインクルードに追加すること.
   `AddPosition`は既存の`Run.cpp`等で使われている既存APIをそのまま使う).
   `TryStartCombatAction()`が呼ばれてtrueを返す(=Combat等へ遷移する)場合でも、
   この揺れ加算自体は無害(Exitで特にクリーンアップ不要. 遷移先StateのEnter()が
   Position自体をリセットするわけではないため、揺れの累積は次にAddPositionした
   差分だけで完結する).

## Non Goals

- 本物のIdleアニメーションクリップの追加・データ変換(別タスク。今回はコードのみの
  一時的な緩和策).
- ボーン単位の呼吸モーション(胸や肩の動き等)。今回はキャラクター全体のY位置への
  単純なサインカーブのみ。
- Run/Combat等、他のStateへの適用(Idleのみ対象).

## Acceptance Criteria

- プレイヤーが立ち止まっている間、キャラクターがごくわずかに上下に揺れ続け、
  完全な静止画には見えなくなる(揺れ幅は`0.02`ワールド単位と小さいため、
  移動や当たり判定への影響は無視できるレベルであることを確認する).
- Idleから他のState(Run/Combat等)へ遷移した直後も違和感のある位置ジャンプが
  発生しない(差分加算方式のため理論上発生しないはずだが、実機で確認すること).
- 既存の全機能(移動・戦闘・コライダー押し出し等)が壊れていない。
- Debug|x64ビルド 0警告0エラー。

## Priority

MEDIUM(ユーザー直接報告。素材が無いための暫定対応)

## Scope

- `SourceCode/00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/00_Idle/Idle.h`
- `SourceCode/00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/00_Idle/Idle.cpp`
- 上記以外のファイルは変更しないこと。

## Known Constraints

- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 着手前に`git status`で現在の作業ツリーに未コミット変更がないか確認すること。
- このタスクはLead Developer(Claude Code)からの直接依頼であり、
  `.ai-project/`配下のProduction Loop・`next_feature.md`・Director承認
  ワークフローとは完全に無関係です。着手前や作業中に`production_loop.py`を
  実行して`WAITING_DIRECTOR`等のゲートを理由に停止しないでください。
