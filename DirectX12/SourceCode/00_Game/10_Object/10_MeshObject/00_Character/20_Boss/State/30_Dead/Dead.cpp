#include "Dead.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"

namespace BossState {

// 初期化.
Dead::Dead(Boss* pOwner) noexcept
	: BossStateBase	( pOwner )
{
}

// 死亡モーションとラグドールを開始.
void Dead::Enter()
{
	ApplyNamedClip("boss_die");
	GetBoss()->SetAttackColliderActive(false);
	GetBoss()->SetDamageColliderActive(false);

	// 攻撃・被弾判定を止めてからラグドールを起動.
	GetBoss()->ActivateDeathRagdoll();
}

} // namespace BossState
