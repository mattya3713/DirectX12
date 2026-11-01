#include "AttackCombo_2.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/60_Combat/CombatTuning.h"

namespace PlayerState {

AttackCombo_2::AttackCombo_2(Player* pOwner) noexcept
	: Combat(pOwner)
{
}

void AttackCombo_2::Enter()
{
	Combat::Enter();

	m_IsHitPushDone = false;

	ApplyComboSpeedToAnimation();
	DecideRushDirection(true); // 最終段のみ移動入力による方向転換を許可(無入力ならBoss方向).

	ApplyNamedAttackClip("dual_sword_ue_attack_stage3_clearance_v1");
	GetPlayer()->SetAnimationLooping(false);
	GetPlayer()->SetAttackAmount(CombatTuning::Get().Attack2Amount);
}

void AttackCombo_2::Update()
{
	// 防御へ抜けた後は旧攻撃の判定/突進/コンボを走らせない.
	if (TryCancelToDefense()) { return; }

	Combat::Update();

	// ヒット成立時、突進方向へ瞬間的に食い込む(手応え演出. 単発).
	if (!m_IsHitPushDone)
	{
		for (const CollisionInfo& info : GetPlayer()->GetAttackCollisionEvents())
		{
			if (!info.IsHit || info.SelfActivationId == 0) { continue; }

			const float dist = CombatTuning::Get().HitPushDistance;
			GetPlayer()->AddPosition({ m_RushDirection.x * dist, 0.0f, m_RushDirection.z * dist });
			m_IsHitPushDone = true;
			break;
		}
	}

	UpdateComboTransition(PlayerState::eID::AttackCombo_0);
}

} // namespace PlayerState
