#pragma once

#include <memory>

#include "99_Utility/StateMachine/StateBase.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : ステートマシン(有限状態機械)の管理クラス.
* @pattern   : State.
**********************************************************************************/

template<typename FsmOwner>
class StateMachine final
{
public:
	explicit StateMachine(FsmOwner* pOwner) noexcept
		: m_pOwner			{ pOwner }
		, m_spCurrentState	{}
	{
	}

	~StateMachine() = default;

	StateMachine(const StateMachine&)            = delete;
	StateMachine& operator=(const StateMachine&) = delete;
	StateMachine(StateMachine&&)                 = delete;
	StateMachine& operator=(StateMachine&&)      = delete;

	/**
	 * @brief 現在のステートを切り替える.
	 * @param spNewState: 次のステート. nullptrなら現在のステートを解除する.
	 */
	void ChangeState(std::shared_ptr<StateBase<FsmOwner>> spNewState)
	{
		// 現在のステートが遷移を禁止していれば切り替えない.
		if (m_spCurrentState && !m_spCurrentState->CanChangeState())
		{
			return;
		}

		// 終了処理を済ませてから次のステートへ切り替える.
		if (m_spCurrentState)
		{
			m_spCurrentState->Exit();
			m_spCurrentState = nullptr;
		}

		m_spCurrentState = spNewState;

		if (m_spCurrentState)
		{
			m_spCurrentState->Enter();
		}
	}

	void Update()
	{
		if (m_spCurrentState) { m_spCurrentState->Update(); }
	}

	void LateUpdate()
	{
		if (m_spCurrentState) { m_spCurrentState->LateUpdate(); }
	}

	void Draw()
	{
		if (m_spCurrentState) { m_spCurrentState->Draw(); }
	}

	// 現在ステートが存在するか.
	operator bool() const noexcept { return m_spCurrentState != nullptr; }

#if _DEBUG
	// CurrentStateの設定.
	const StateBase<FsmOwner>* GetDebugCurrentState() const noexcept { return m_spCurrentState.get(); }
#endif

private:
	FsmOwner*                          m_pOwner;           // 所有者(非所有).
	std::shared_ptr<StateBase<FsmOwner>> m_spCurrentState; // 現在のステート.
};
