#include "99_Utility/StateMachine/StateMachine.h"
#include "99_Utility/ObjectPool/ObjectPool.h"

#include <memory>

namespace {
	constexpr int UPDATE_PHASE      = 0;
	constexpr int LATE_UPDATE_PHASE = 1;
	constexpr int DRAW_PHASE        = 2;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : 遷移元の終了処理と破棄を記録するテスト用の所有者.
	**********************************************************************************/
	struct Owner final
	{
		StateMachine<Owner>* pMachine{};   // ステートマシン(非所有).
		bool IsDestroyed{};                // 遷移元が破棄されたか.
		bool IsAliveAfterTransition{};     // 遷移直後も遷移元が生存していたか.
		int ExitCount{};                    // 遷移元の終了処理の回数.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : 遷移先に使うテスト用ステート.
	* @pattern   : State.
	**********************************************************************************/
	class NextState final : public StateBase<Owner>
	{
	public:
		explicit NextState(Owner* pOwner) noexcept : StateBase{ pOwner } {}
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : 遷移不可の状態で各コールバックを数えるテスト用ステート.
	* @pattern   : State.
	**********************************************************************************/
	class PassiveState final : public StateBase<Owner>
	{
	public:
		/**********************************************************
		* @brief         : 初期化.
		* @param[in]     : pOwner 所有者.
		* @param[in,out] : Calls  コールバックの呼び出し回数.
		**********************************************************/
		PassiveState(Owner* pOwner, int& Calls) noexcept
			: StateBase { pOwner }
			, m_Calls   { Calls }
		{
		}

		bool CanChangeState() const noexcept override { return false; }
		void Update() noexcept override { ++m_Calls; }
		void LateUpdate() noexcept override { ++m_Calls; }
		void Draw() noexcept override { ++m_Calls; }

	private:
		int& m_Calls; // 呼び出し回数への参照.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : 指定されたコールバックから別のステートへ遷移する.
	* @pattern   : State.
	**********************************************************************************/
	class TransitionState final : public StateBase<Owner>
	{
	public:
		/**********************************************************
		* @brief     : 初期化.
		* @param[in] : pOwner 所有者.
		* @param[in] : Phase  遷移を起こすコールバック.
		**********************************************************/
		TransitionState(Owner* pOwner, int Phase) noexcept
			: StateBase { pOwner }
			, m_Phase   { Phase }
		{
		}

		~TransitionState() noexcept override { m_pOwner->IsDestroyed = true; }

		void Update() override { if (m_Phase == UPDATE_PHASE) { Transition(); } }
		void LateUpdate() override { if (m_Phase == LATE_UPDATE_PHASE) { Transition(); } }
		void Draw() override { if (m_Phase == DRAW_PHASE) { Transition(); } }
		void Exit() noexcept override { ++m_pOwner->ExitCount; }

	private:
		// 遷移が戻った時点で、呼び出し中の遷移元が生存しているかを記録する.
		void Transition()
		{
			Owner* p_owner{ m_pOwner };
			p_owner->pMachine->ChangeState(std::make_shared<NextState>(p_owner));
			p_owner->IsAliveAfterTransition = !p_owner->IsDestroyed;
		}

	private:
		int m_Phase; // 遷移を起こすコールバック.
	};

	struct PoolOwner;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : 更新中に現在のステートを解除するプール用ステート.
	* @pattern   : State.
	**********************************************************************************/
	class PooledState final : public StateBase<PoolOwner>
	{
	public:
		explicit PooledState(PoolOwner* pOwner) noexcept : StateBase{ pOwner } {}
		void Update() override;
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : コールバック中のプールの使用状況を記録する所有者.
	**********************************************************************************/
	struct PoolOwner final
	{
		StateMachine<PoolOwner>* pMachine{}; // ステートマシン(非所有).
		ObjectPool<PooledState>* pPool{};    // ステートのプール(非所有).
		bool IsActiveDuringCallback{};       // 更新中はプールで使用中だったか.
	};

	// ステートの解除直後にプールで使用中かを確認する.
	void PooledState::Update()
	{
		PoolOwner* p_owner{ m_pOwner };
		p_owner->pMachine->ChangeState(nullptr);
		p_owner->IsActiveDuringCallback = p_owner->pPool->GetActiveCount() == 1;
	}
}

int main()
{
	// 各コールバックの遷移中は元のステートが生存する.
	for (int phase{ UPDATE_PHASE }; phase <= DRAW_PHASE; ++phase)
	{
		Owner owner{};
		StateMachine<Owner> machine{ &owner };
		owner.pMachine = &machine;
		machine.ChangeState(std::make_shared<TransitionState>(&owner, phase));
		if (phase == UPDATE_PHASE) { machine.Update(); }
		else if (phase == LATE_UPDATE_PHASE) { machine.LateUpdate(); }
		else { machine.Draw(); }
		if (!owner.IsAliveAfterTransition || !owner.IsDestroyed || owner.ExitCount != 1 || !machine) { return phase + 1; }
	}

	// 遷移できないステートが処理を継続する.
	Owner owner{};
	int calls{};
	StateMachine<Owner> machine{ &owner };
	machine.ChangeState(std::make_shared<PassiveState>(&owner, calls));
	machine.ChangeState(std::make_shared<NextState>(&owner));
	machine.Update();
	machine.LateUpdate();
	machine.Draw();
	if (calls != 3) { return 4; }

	// プールのステートはコールバックの終了後に返却される.
	ObjectPool<PooledState> pool{};
	PoolOwner pool_owner{};
	StateMachine<PoolOwner> pooled_machine{ &pool_owner };
	pool_owner.pMachine = &pooled_machine;
	pool_owner.pPool = &pool;
	pooled_machine.ChangeState(pool.AcquireShared(&pool_owner));
	pooled_machine.Update();
	if (!pool_owner.IsActiveDuringCallback || pool.GetActiveCount() != 0 || pool.GetFreeCount() != 1) { return 5; }
	return 0;
}
