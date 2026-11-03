#pragma once

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : ステートマシン(有限状態機械)の状態の基底クラス.
* @pattern   : State.
**********************************************************************************/

template<typename FsmOwner>
class StateBase
{
public:
	explicit StateBase(FsmOwner* pOwner) noexcept
		: m_pOwner	{ pOwner }
	{
	}

	virtual ~StateBase() = default;

	StateBase(const StateBase&)            = delete;
	StateBase& operator=(const StateBase&) = delete;
	StateBase(StateBase&&)                 = delete;
	StateBase& operator=(StateBase&&)      = delete;

	// 状態に入った時の処理.
	virtual void Enter() {}

	virtual void Update() {}

	virtual void LateUpdate() {}

	virtual void Draw() {}

	// 状態から出る時の処理.
	virtual void Exit() {}

	// ステート遷移を許可するか(既定では許可する).
	virtual bool CanChangeState() const { return true; }

	// 所有者を差し替える. プール再利用時、Enterより前に呼ぶ.
	// 所有者はステートの利用中に解放しない.
	void Reset(FsmOwner* pOwner) noexcept { m_pOwner = pOwner; }

protected:
	FsmOwner* m_pOwner; // 所有者(非所有).
};
