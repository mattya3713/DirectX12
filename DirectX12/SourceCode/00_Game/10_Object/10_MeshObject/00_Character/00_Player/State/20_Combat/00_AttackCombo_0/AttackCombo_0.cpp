#include "AttackCombo_0.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/60_Combat/CombatTuning.h"

namespace PlayerState {

// 初期化.
AttackCombo_0::AttackCombo_0(Player* pOwner) noexcept
	: Combat	( pOwner )
{
}

// 1段目の攻撃を開始.
void AttackCombo_0::Enter()
{
	Combat::Enter();

	ApplyComboSpeedToAnimation();
	// 入力で向きを変えず、相手へ踏み込む.
	DecideRushDirection(false);

	ApplyNamedAttackClip("dual_sword_ue_attack_stage1_clearance_v1");
	GetPlayer()->SetAnimationLooping(false);
	GetPlayer()->SetAttackAmount(CombatTuning::Get().Attack0Amount);
}

// 防御入力と次段への遷移を更新.
void AttackCombo_0::Update()
{
	// 防御へ抜けた後は旧攻撃の判定/コンボを走らせない.
	if (TryCancelToDefense()) { return; }

	Combat::Update();

	UpdateComboTransition(PlayerState::eID::AttackCombo_1);
}

} // namespace PlayerState
