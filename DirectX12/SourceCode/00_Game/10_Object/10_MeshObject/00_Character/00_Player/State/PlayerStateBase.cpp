#include "PlayerStateBase.h"

#include <cmath>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	constexpr float FACING_ROTATE_SPEED = 720.0f; // 振り向き速度(度/秒).
	constexpr float MOVE_VEC_EPSILON    = 1e-4f;  // 移動量の閾値.
}

// 初期化.
PlayerStateBase::PlayerStateBase(Player* pOwner) noexcept
	: StateBase<Player> ( pOwner )
{
}

// 移動方向へ向きを更新.
void PlayerStateBase::LateUpdate()
{
	const DirectX::XMFLOAT3& move_vec = m_pOwner->GetMoveVec();

	// 移動していなければ向きを変えない.
	if (std::fabs(move_vec.x) < MOVE_VEC_EPSILON && std::fabs(move_vec.z) < MOVE_VEC_EPSILON)
	{
		return;
	}

	// +Zを正面として目標角度を算出.
	const float target_angle_rad = std::atan2f(move_vec.x, move_vec.z);
	const float target_angle_deg = target_angle_rad * (180.0f / DirectX::XM_PI);

	m_pOwner->RotateToTarget(target_angle_deg, FACING_ROTATE_SPEED);
}

// 名前を指定してアニメーションを再生.
void PlayerStateBase::ApplyNamedClip(const char* ClipName) const
{
	m_pOwner->PlayNamedClip(ClipName);
}

// 戦闘入力に応じてステートを切り替える.
bool PlayerStateBase::TryStartCombatAction() const
{
	VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
	if (!p_pad) { return false; }

	// ゲージが最大なら必殺技へ遷移.
	// 入力初回フレームはPressが立たないためDownも受ける.
	if ((p_pad->IsActionDown(VirtualPad::eGameAction::SpecialAttack) ||
		 p_pad->IsActionPress(VirtualPad::eGameAction::SpecialAttack)) &&
		GetPlayer()->GetCurrentUltValue() >= GetPlayer()->GetMaxUltValue())
	{
		GetPlayer()->ChangeState(PlayerState::eID::SpecialMove);
		return true;
	}

	if (p_pad->IsActionDown(VirtualPad::eGameAction::Dodge))
	{
		GetPlayer()->ChangeState(PlayerState::eID::DodgeExecute);
		return true;
	}

	if (p_pad->IsActionDown(VirtualPad::eGameAction::Parry))
	{
		GetPlayer()->ChangeState(PlayerState::eID::Parry);
		return true;
	}

	// 攻撃と防御が同時入力のときは防御を優先する.
	// 入力初回フレームはPressが立たないためDownも受ける.
	if (p_pad->IsActionDown(VirtualPad::eGameAction::Attack) ||
		p_pad->IsActionPress(VirtualPad::eGameAction::Attack))
	{
		GetPlayer()->ChangeState(PlayerState::eID::AttackCombo_0);
		return true;
	}

	return false;
}
