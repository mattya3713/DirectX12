# Current Task — シーン切り替え直後のPlayerクラッシュ修正(ObjectPoolの所有者更新漏れ)

## Goal

シーン切り替え(Scene→MainScene再読込)直後に、新しい`Player`のコンストラクタ内
`ChangeState(Idle)`→`Idle::Enter()`→`GetCurrentAnimationSeconds()`で
アクセス違反クラッシュする。原因は`ObjectPool<T>::Acquire()`が、プールから
**再利用**したオブジェクトに対してコンストラクタ引数(新しい所有者ポインタ)を
反映していないこと。

## Why Now

ユーザーが実機でVisual Studioのデバッガーにより再現・報告(クラッシュ発生中に
コールスタックを直接確認済み)。ゲームが即座に落ちる重大なバグ。

## 原因(調査済み。以下の通り正確に把握している)

- `SourceCode/00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.cpp`
  24〜39行目: `GetIdleStatePool()`/`GetRunStatePool()`が関数ローカル`static`の
  `ObjectPool<PlayerState::Idle>`/`ObjectPool<PlayerState::Run>`を保持している。
  `static`ローカル変数はプログラム全体で1つだけ存在し、**シーン切り替えをまたいで
  生き続ける**(MainSceneが破棄されて新しいMainSceneが作られても、このプール自体は
  破棄されない)。
- 194〜199行目付近、`Player::ChangeState(PlayerState::eID::Idle)`は
  `m_StateMachine.ChangeState(GetIdleStatePool().AcquireShared(this));`と、
  **毎回`this`(現在のPlayerインスタンス)を渡している**。
- `SourceCode/99_Utility/ObjectPool/ObjectPool.h`の`Acquire()`
  (33〜61行目):
  ```cpp
  template<typename... Args>
  T* Acquire(Args&&... Args_)
  {
      T* p_object = nullptr;
      if (m_Free.empty())
      {
          m_Owned.push_back(std::make_unique<T>(std::forward<Args>(Args_)...)); // 新規生成時のみArgs_を使う
          p_object = m_Owned.back().get();
          ...
      }
      else
      {
          p_object = m_Free.back(); // ★再利用時はArgs_を一切使っていない★
          m_Free.pop_back();
      }
      if constexpr (Poolable<T>)
      {
          p_object->Reset(); // 引数無しのReset()しか呼べない(Poolable conceptが引数無し前提のため)
      }
      ...
  }
  ```
  **再利用(`m_Free`が空でない)パスでは、渡された`this`(新しいPlayer*)が
  完全に無視される。** `PlayerState::Idle`/`Run`(`StateBase<Player>`由来の
  `m_pOwner`)は自身のコンストラクタでしか所有者ポインタを設定できず、
  再利用時に更新する手段が無い。
- 結果: 1回目のシーンで`Idle`状態オブジェクトが生成され(所有者=Player#1)、
  一度プールへ返却される。シーン切り替えでPlayer#1が破棄される。次のシーンで
  新しいPlayer#2が生成され、`ChangeState(Idle)`が呼ばれると、プールは
  「空いている」その同じ`Idle`オブジェクトを**Player#2のポインタを渡したにも
  関わらず無視して**再利用する。結果、この`Idle`オブジェクトの所有者ポインタは
  **既に破棄されたPlayer#1を指したまま**になる。`Idle::Enter()`が
  `GetPlayer()`(=Player#1への破棄済みポインタ)経由で`m_spMesh`等へアクセスし、
  解放済みメモリの読み取りでクラッシュする。

## Required Behavior

### 1. `SourceCode/99_Utility/StateMachine/StateBase.h`

`StateBase<FSM_Owner>`に、所有者ポインタを再設定できる公開メソッドを追加する:

```cpp
// プールからの再利用時に所有者を差し替える(Enter/Update等は別途呼ばれる前提.
// ここでは所有者ポインタの更新のみ行う).
void Reset(FSM_Owner* pOwner) noexcept { m_pOwner = pOwner; }
```

(`m_pOwner`は既に`protected`メンバとして存在する。単純な再代入のみでよい)。

### 2. `SourceCode/99_Utility/ObjectPool/ObjectPool.h`

`Acquire()`内の、現在は`Poolable<T>`(引数無しの`Reset()`)だけをチェックしている
箇所を、**`Acquire()`に渡されたのと同じ引数で呼べる`Reset(Args...)`があれば
それを呼ぶ**形に変更する。既存の引数無し`Reset()`利用箇所(`ParticleSystem`内の
`ObjectPool<Particle>`。`Acquire()`を引数無しで呼んでいる)は、`Args`が空になる
ため今まで通り引数無し`Reset()`が呼ばれ、動作は変わらない。

変更前:
```cpp
if constexpr (Poolable<T>)
{
    p_object->Reset();
}
```

変更後(C++20のアドホックrequires式でコンパイル時に判定する):
```cpp
if constexpr (requires { p_object->Reset(std::forward<Args>(Args_)...); })
{
    p_object->Reset(std::forward<Args>(Args_)...);
}
```

この呼び出しは、新規生成(`m_Free.empty()`)・再利用のどちらの分岐後でも
(既存コードと同じ位置で)無条件に行ってよい(新規生成直後に同じ引数で
`Reset()`を呼んでも、所有者ポインタが同じ値へ再代入されるだけで無害。
既存の`Particle::Reset()`も同様に無害な設計になっているはず)。

`concept Poolable`が他で使われていなければ削除してよいが、影響範囲の確認だけ
すること(`grep`等で`Poolable<`の使用箇所を確認し、`ObjectPool.h`以外に
無ければ削除、あれば残す)。

## Non Goals

- `ObjectPool`のプール自体をシーン単位で破棄・再生成する設計変更(今回は
  「再利用時に所有者を正しく更新する」というピンポイント修正のみで解決する。
  プールが`static`でシーンをまたいで生存すること自体は許容する)。
- `Idle`/`Run`以外のPlayerステート、Enemy/Bossステートへのプール導入(今回は
  既存のバグ修正のみ)。
- `ObjectPool`の他の挙動(`Release`/`ForEachActive`等)の変更。

## Acceptance Criteria

- 「Scene」パネルから`MainScene`→`AnimationTuning`→`MainScene`のように
  何度シーンを切り替えても、`Idle`/`Run`状態を経由するPlayerの生成が
  クラッシュしない。
- 既存の全機能(通常のPlayer移動・戦闘・アニメーション、ParticleSystemの
  既存プール利用)が壊れていない。
- Debug|x64ビルド 0警告0エラー。

## Priority

CRITICAL(ゲームが即座に落ちる重大バグ。実機で再現・コールスタック確認済み)

## Scope

- `SourceCode/99_Utility/StateMachine/StateBase.h`
- `SourceCode/99_Utility/ObjectPool/ObjectPool.h`
- 上記以外のファイルは変更しないこと(`Player.cpp`等の呼び出し側は変更不要。
  引数を渡す呼び出し方自体は既に正しいため)。

## Known Constraints

- UTF-8 BOM必須、`using`宣言禁止等`docs/coding-rules.md`準拠。
- 着手前に`git status`で現在の作業ツリーに未コミット変更がないか確認すること。
- `ObjectPool.h`はテンプレートで`ParticleSystem`からも使われているため、
  変更後に該当箇所(`SourceCode/10_Ggraphic/20_Render/Particle/ParticleSystem.h/.cpp`)
  の呼び出し方(`Acquire()`が引数無しで呼ばれていること)が壊れていないか
  必ず確認すること(ファイル自体の変更は不要なはず)。
- このタスクはLead Developer(Claude Code)からの直接依頼であり、
  `.ai-project/`配下のProduction Loop・`next_feature.md`・Director承認
  ワークフローとは完全に無関係です。着手前や作業中に`production_loop.py`を
  実行して`WAITING_DIRECTOR`等のゲートを理由に停止しないでください。
