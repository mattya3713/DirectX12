#include "Idle.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	constexpr float INPUT_EPSILON_SQ = 1e-4f; // 入力を「無し」とみなす閾値(2乗).
}

namespace PlayerState {

// 初期化.
Idle::Idle(Player* pOwner) noexcept
	: PlayerStateBase		( pOwner )
	, m_ElapsedTime			{ 0.0f }
	, m_PreviousBobOffset	{ 0.0f }
{
}

// 待機開始.
void Idle::Enter()
{
	// 前ステートの移動量を持ち越さない.
	GetPlayer()->SetMoveVec({}, PlayerAccess::MovementKey{});

	ApplyNamedClip("dual_sword_ue_idle_fk_v1");

	m_ElapsedTime = 0.0f;
	m_PreviousBobOffset = 0.0f;
}

// 待機中の入力を確認.
void Idle::Update()
{
	if (TryStartCombatAction()) { return; }

	VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
	if (!p_pad) { return; }

	const DirectX::XMFLOAT2 input_vec = p_pad->GetAxisInput(VirtualPad::eGameAxisAction::Move);

	// 移動入力があれば走りへ遷移.
	if (input_vec.x * input_vec.x + input_vec.y * input_vec.y > INPUT_EPSILON_SQ)
	{
		GetPlayer()->ChangeState(PlayerState::eID::Run);
	}
}

} // namespace PlayerState
