#include "AttackCombo_2.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/60_Combat/CombatTuning.h"

namespace PlayerState {

// 初期化.
AttackCombo_2::AttackCombo_2(Player* pOwner) noexcept
	: Combat			( pOwner )
	, m_IsHitPushDone	{ false }
{
}

// 3段目の攻撃を開始.
void AttackCombo_2::Enter()
{
	Combat::Enter();

	m_IsHitPushDone = false;

	ApplyComboSpeedToAnimation();
	// 最終段は入力方向へ向き直る. 無入力なら相手へ踏み込む.
	DecideRushDirection(true);

	ApplyNamedAttackClip("dual_sword_ue_attack_stage3_clearance_v1");
	GetPlayer()->SetAnimationLooping(false);
	GetPlayer()->SetAttackAmount(CombatTuning::Get().Attack2Amount);
}

// 防御入力と命中後の押し込みを更新.
void AttackCombo_2::Update()
{
	// 防御へ抜けた後は旧攻撃の判定/突進/コンボを走らせない.
	if (TryCancelToDefense()) { return; }

	Combat::Update();

	// 最初の命中時だけ突進方向へ押し込む.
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
