#include "AttackCombo_0.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/60_Combat/CombatTuning.h"

namespace PlayerState {

AttackCombo_0::AttackCombo_0(Player* pOwner) noexcept
	: Combat(pOwner)
{
}

void AttackCombo_0::Enter()
{
	Combat::Enter();

	ApplyComboSpeedToAnimation();
	DecideRushDirection(false); // 1段目はBoss方向へ突進(方向転換なし).

	ApplyNamedAttackClip("dual_sword_ue_attack_stage1_clearance_v1");
	GetPlayer()->SetAnimationLooping(false);
	GetPlayer()->SetAttackAmount(CombatTuning::Get().Attack0Amount);
}

void AttackCombo_0::Update()
{
	// 防御へ抜けた後は旧攻撃の判定/コンボを走らせない.
	if (TryCancelToDefense()) { return; }

	Combat::Update();

	UpdateComboTransition(PlayerState::eID::AttackCombo_1);
}

} // namespace PlayerState
