#pragma once

#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/Character.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/State/EnemyStateID.h"
#include "99_Utility/StateMachine/StateMachine.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : 追跡と攻撃を行う敵キャラクター.
**********************************************************************************/

class Enemy : public Character
{
public:
	Enemy();
	~Enemy() override;

	// 毎フレーム更新(現在ステートのUpdate/LateUpdateを順に呼ぶ).
	void Update() override;

	// ステートを変更する(EnemyState::eIDから対応するステートを生成しStateMachineへ渡す).
	void ChangeState(EnemyState::eID Id);

	/**********************************************************
	* @brief     : 敵の移動速度とHPを設定する.
	* @param[in] : MoveSpeed 移動速度.
	* @param[in] : MaxHP     最大HP.
	**********************************************************/
	void ApplyTuning(float MoveSpeed, float MaxHP) noexcept
	{
		m_MoveSpeed = MoveSpeed;
		SetHealth(MaxHP, MaxHP);
	}

public: // Getter・Setter.

	// ターゲット位置の設定.
	const DirectX::XMFLOAT3& GetTargetPos() const noexcept { return m_TargetPos; }
	void SetTargetPos(const DirectX::XMFLOAT3& TargetPos) noexcept { m_TargetPos = TargetPos; }

	// AIの調整値の取得.
	float GetMoveSpeed() const noexcept { return m_MoveSpeed; }
	float GetAggroRange() const noexcept { return m_AggroRange; }
	float GetAttackRange() const noexcept { return m_AttackRange; }
	float GetLoseRange() const noexcept { return m_LoseRange; }

	// 現在のステートIDの取得.
	EnemyState::eID GetCurrentStateID() const noexcept { return m_CurrentStateID; }

protected:
	/**********************************************************
	* @brief     : 索敵範囲と移動速度を指定して初期化する.
	* @param[in] : MoveSpeed   移動速度.
	* @param[in] : AggroRange  追跡を始める距離.
	* @param[in] : AttackRange 攻撃を始める距離.
	* @param[in] : LoseRange   追跡をやめる距離.
	**********************************************************/
	Enemy(float MoveSpeed, float AggroRange, float AttackRange, float LoseRange);

private:
	StateMachine<Enemy> m_StateMachine; // 現在ステートの保持・更新.
	DirectX::XMFLOAT3  m_TargetPos;      // ターゲットの位置.
	EnemyState::eID    m_CurrentStateID; // 現在のステートID.

	float m_MoveSpeed;   // 追跡移動速度(単位/秒). 既定値はコンストラクタ参照.
	float m_AggroRange;  // この距離以内でIdle→Chase.
	float m_AttackRange; // この距離以内でChase→Attack.
	float m_LoseRange;   // この距離を超えたら追跡を諦めてIdleへ戻る.
};
