#include "Chase.h"

#include <cmath>

#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/Enemy.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"

namespace {
	constexpr float CHASE_ROTATE_SPEED = 360.0f; // 追跡中の振り向き速度(度/秒).
}

namespace EnemyState {

// 初期化.
Chase::Chase(Enemy* pOwner) noexcept
	: EnemyStateBase ( pOwner )
{
}

// ターゲットを追跡し、距離に応じて遷移.
void Chase::Update()
{
	const float distance_sq = DistanceSqToTargetXZ();

	// 見失う距離を超えたら待機へ戻る.
	if (distance_sq > GetEnemy()->GetLoseRange() * GetEnemy()->GetLoseRange())
	{
		GetEnemy()->ChangeState(EnemyState::eID::Idle);
		return;
	}

	// 攻撃範囲に入ったら攻撃へ遷移.
	if (distance_sq <= GetEnemy()->GetAttackRange() * GetEnemy()->GetAttackRange())
	{
		GetEnemy()->ChangeState(EnemyState::eID::Attack);
		return;
	}

	GetEnemy()->RotateToTarget(AngleToTargetDeg(), CHASE_ROTATE_SPEED);

	// 現在の向きへ前進.
	const float yaw = GetEnemy()->GetTransform().Rotation.y;
	const float speed_and_delta = GetEnemy()->GetMoveSpeed() * GameTime::GetDeltaTime();
	GetEnemy()->AddPosition({ std::sinf(yaw) * speed_and_delta, 0.0f, std::cosf(yaw) * speed_and_delta });
}

} // namespace EnemyState
