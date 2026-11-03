#include "EnemyStateBase.h"

#include <cmath>

#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/Enemy.h"

// 初期化.
EnemyStateBase::EnemyStateBase(Enemy* pOwner) noexcept
	: StateBase<Enemy> ( pOwner )
{
}

// ターゲットまでの水平距離を算出.
float EnemyStateBase::DistanceToTargetXZ() const noexcept
{
	return std::sqrtf(DistanceSqToTargetXZ());
}

// ターゲットまでの水平距離の2乗を算出.
float EnemyStateBase::DistanceSqToTargetXZ() const noexcept
{
	const DirectX::XMFLOAT3& self_pos   = m_pOwner->GetPosition();
	const DirectX::XMFLOAT3& target_pos = m_pOwner->GetTargetPos();

	const float dx = target_pos.x - self_pos.x;
	const float dz = target_pos.z - self_pos.z;

	return dx * dx + dz * dz;
}

// ターゲットへ向く角度を算出.
float EnemyStateBase::AngleToTargetDeg() const noexcept
{
	const DirectX::XMFLOAT3& self_pos   = m_pOwner->GetPosition();
	const DirectX::XMFLOAT3& target_pos = m_pOwner->GetTargetPos();

	const float dx = target_pos.x - self_pos.x;
	const float dz = target_pos.z - self_pos.z;

	// +Zを正面とする角度を度へ変換.
	return std::atan2f(dx, dz) * (180.0f / DirectX::XM_PI);
}
