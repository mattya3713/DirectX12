#include "Dead.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/Enemy.h"

namespace EnemyState {

// 初期化.
Dead::Dead(Enemy* pOwner) noexcept
	: EnemyStateBase ( pOwner )
{
}

// 死亡時の攻撃・被弾判定を無効化.
void Dead::Enter()
{
	GetEnemy()->SetAttackColliderActive(false);
	GetEnemy()->SetDamageColliderActive(false);
}

} // namespace EnemyState
