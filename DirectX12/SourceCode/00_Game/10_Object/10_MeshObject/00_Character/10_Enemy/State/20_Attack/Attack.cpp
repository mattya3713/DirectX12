#include "Attack.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/Enemy.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"

namespace {
	constexpr float ATTACK_WINDUP_TIME   = 0.4f;   // 予備動作(秒).
	constexpr float ATTACK_ACTIVE_TIME   = 0.2f;   // 攻撃判定の有効時間(秒).
	constexpr float ATTACK_RECOVERY_TIME = 0.5f;   // 後隙(秒).

	constexpr float ATTACK_TOTAL_TIME    = ATTACK_WINDUP_TIME + ATTACK_ACTIVE_TIME + ATTACK_RECOVERY_TIME;

	constexpr float ATTACK_AMOUNT        = 10.0f;  // 攻撃力.
	constexpr float ATTACK_ROTATE_SPEED  = 720.0f; // 振り向き速度(度/秒).
}

namespace EnemyState {

// 初期化.
Attack::Attack(Enemy* pOwner) noexcept
	: EnemyStateBase	( pOwner )
	, m_ElapsedTime		{ 0.0f }
{
}

// 攻撃開始.
void Attack::Enter()
{
	m_ElapsedTime = 0.0f;
	GetEnemy()->SetAttackColliderActive(false);
	GetEnemy()->SetAttackAmount(ATTACK_AMOUNT);
}

// 攻撃判定と終了時の遷移を更新.
void Attack::Update()
{
	m_ElapsedTime += GameTime::GetDeltaTime();

	GetEnemy()->RotateToTarget(AngleToTargetDeg(), ATTACK_ROTATE_SPEED);

	// 予備動作の終了後から後隙に入るまで攻撃判定を有効化.
	const bool in_active_window =
		m_ElapsedTime >= ATTACK_WINDUP_TIME &&
		m_ElapsedTime <  ATTACK_WINDUP_TIME + ATTACK_ACTIVE_TIME;
	GetEnemy()->SetAttackColliderActive(in_active_window);

	// 攻撃が終わったら、見失っていなければ追跡を再開.
	if (m_ElapsedTime >= ATTACK_TOTAL_TIME)
	{
		const bool target_in_range = DistanceSqToTargetXZ() <= GetEnemy()->GetLoseRange() * GetEnemy()->GetLoseRange();
		GetEnemy()->ChangeState(target_in_range ? EnemyState::eID::Chase : EnemyState::eID::Idle);
	}
}

// 攻撃判定を無効化.
void Attack::Exit()
{
	GetEnemy()->SetAttackColliderActive(false);
}

} // namespace EnemyState
