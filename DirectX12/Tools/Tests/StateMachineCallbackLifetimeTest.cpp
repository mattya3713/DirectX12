#include "99_Utility/StateMachine/StateMachine.h"
#include "99_Utility/ObjectPool/ObjectPool.h"
#include <memory>

struct Owner {
    StateMachine<Owner>* machine{};
    bool destroyed{};
    bool alive_after_transition{};
    int exits{};
};
class NextState final : public StateBase<Owner> {
public:
    explicit NextState(Owner* pOwner) : StateBase{pOwner} {}
};
/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/10.
* @brief     : 遷移不可の状態で各コールバックを数えるテスト用ステート.
* @pattern   : State.
**********************************************************************************/
class PassiveState final : public StateBase<Owner> {
public:
    /**********************************************************
    * @brief     : 初期化.
    * @param[in] : pOwner 所有者.
    * @param[in] : Calls  コールバックの呼び出し回数.
    **********************************************************/
    PassiveState(Owner* pOwner, int& Calls)
        : StateBase{ pOwner }
        , m_Calls{ Calls }
    {}
    bool CanChangeState() const override { return false; }
    void Update() override { ++m_Calls; }
    void LateUpdate() override { ++m_Calls; }
    void Draw() override { ++m_Calls; }
private:
    int& m_Calls; // 呼び出し回数への参照.
};
class TransitionState final : public StateBase<Owner> {
public:
    TransitionState(Owner* pOwner, int Mode) : StateBase{pOwner}, mode_{Mode} {}
    ~TransitionState() override { m_pOwner->destroyed = true; }
    void Update() override { if (mode_ == 0) Transition(); }
    void LateUpdate() override { if (mode_ == 1) Transition(); }
    void Draw() override { if (mode_ == 2) Transition(); }
    void Exit() override { ++m_pOwner->exits; }
private:
    void Transition() {
        Owner* owner{ m_pOwner };
        owner->machine->ChangeState(std::make_shared<NextState>(owner));
        owner->alive_after_transition = !owner->destroyed;
    }
    int mode_;
};
struct PoolOwner;
class PooledState final : public StateBase<PoolOwner> {
public:
    explicit PooledState(PoolOwner* pOwner) : StateBase{pOwner} {}
    void Update() override;
};
struct PoolOwner {
    StateMachine<PoolOwner>* machine{};
    ObjectPool<PooledState>* pool{};
    bool active_during_callback{};
};
void PooledState::Update() {
    PoolOwner* owner{ m_pOwner };
    owner->machine->ChangeState(nullptr);
    owner->active_during_callback = owner->pool->GetActiveCount() == 1;
}
int main() {
    // 各コールバックの遷移中は元のステートが生存する.
    for (int mode{}; mode != 3; ++mode) {
        Owner owner{};
        StateMachine<Owner> machine{ &owner };
        owner.machine = &machine;
        machine.ChangeState(std::make_shared<TransitionState>(&owner, mode));
        if (mode == 0) machine.Update();
        else if (mode == 1) machine.LateUpdate();
        else machine.Draw();
        if (!owner.alive_after_transition || !owner.destroyed || owner.exits != 1 || !machine) return mode + 1;
    }
    // 遷移できないステートが処理を継続する.
    Owner owner{};
    StateMachine<Owner> machine{ &owner };
    owner.machine = &machine;
    int calls{};
    machine.ChangeState(std::make_shared<PassiveState>(&owner, calls));
    machine.ChangeState(std::make_shared<NextState>(&owner));
    machine.Update();
    machine.LateUpdate();
    machine.Draw();
    if (calls != 3) return 4;
    // プールのステートはコールバックの終了後に解放される.
    ObjectPool<PooledState> pool{};
    PoolOwner pool_owner{};
    StateMachine<PoolOwner> pooled_machine{ &pool_owner };
    pool_owner.machine = &pooled_machine;
    pool_owner.pool = &pool;
    pooled_machine.ChangeState(pool.AcquireShared(&pool_owner));
    pooled_machine.Update();
    if (!pool_owner.active_during_callback || pool.GetActiveCount() != 0 || pool.GetFreeCount() != 1) return 5;
    return 0;
}
