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

	ApplyNamedClip("player_attack3");
	GetPlayer()->SetAttackAmount(CombatTuning::Get().Attack2Amount);
}

void AttackCombo_2::Update()
{
	Combat::Update();

	// ヒット成立時、突進方向へ瞬間的に食い込む(手応え演出. 単発).
	if (!m_IsHitPushDone)
	{
		for (const CollisionInfo& info : GetPlayer()->GetAttackCollisionEvents())
		{
			if (!info.IsHit || info.AttackActivationId == 0) { continue; }

			const float dist = CombatTuning::Get().HitPushDistance;
			GetPlayer()->AddPosition({ m_RushDirection.x * dist, 0.0f, m_RushDirection.z * dist });
			m_IsHitPushDone = true;
			break;
		}
	}

	// コンボ入力が続く限り1段目へループする(3段で終わりの固定コンボではない).
	if (UpdateComboInput())
	{
		GetPlayer()->ChangeState(PlayerState::eID::AttackCombo_0);
		return;
	}

	if (m_CurrentTime >= m_ComboEndTime)
	{
		GetPlayer()->ChangeState(PlayerState::eID::Idle);
	}
}

} // namespace PlayerState
