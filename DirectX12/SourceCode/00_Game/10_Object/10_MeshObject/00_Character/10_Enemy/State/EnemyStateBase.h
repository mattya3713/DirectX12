#pragma once

#include "99_Utility/StateMachine/StateBase.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/State/EnemyStateID.h"

class Enemy;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : 敵ステートの距離・角度計算.
* @pattern   : State.
**********************************************************************************/

class EnemyStateBase : public StateBase<Enemy>
{
public:
	explicit EnemyStateBase(Enemy* pOwner) noexcept;
	~EnemyStateBase() override = default;

	// StateIDの設定.
	virtual EnemyState::eID GetStateID() const noexcept = 0;

protected:
	// ターゲットまでの水平距離.
	float DistanceToTargetXZ() const noexcept;

	// 閾値との比較に使う水平距離の2乗.
	float DistanceSqToTargetXZ() const noexcept;

	// ターゲットへ向く角度(度).
	float AngleToTargetDeg() const noexcept;

	// Enemyの設定.
	Enemy* GetEnemy() const noexcept { return m_pOwner; }
};
