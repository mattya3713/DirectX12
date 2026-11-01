#include "KnockBack.h"

#include <cmath>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/00_GameLoop/Time/Time.h"

namespace {
	constexpr float GRAVITY                    = 20.0f; // 重力加速度(単位/秒^2).
	constexpr float HORIZONTAL_DAMPING_RATE    = 1.5f;  // 水平速度の減衰率(指数/秒. フレームレート非依存).
	constexpr float GROUND_Y                   = 0.0f;  // 地面の高さ(着地判定).
}

namespace PlayerState {

KnockBack::KnockBack(Player* pOwner) noexcept
	: PlayerStateBase(pOwner)
{
}

void KnockBack::Enter()
{
	ApplyNamedClip("dual_sword_ue_hit_fk_v1");
	GetPlayer()->SetAnimationLooping(false);

	// 吹き飛び初速はPlayer::OnDamaged()が被弾時に計算して保持しているものを受け取る.
	m_Physics.SetVelocity(GetPlayer()->GetKnockBackVelocity());

	// 後方へのけぞる間は被弾時の正面を保つ.
	GetPlayer()->SetMoveVec({}, PlayerAccess::MovementKey{});
}

void KnockBack::LateUpdate()
{
	const float delta_time = GameTime::GetDeltaTime();

	// 重力・水平減衰・積分はPhysicsBodyへ委譲する.
	m_Physics.ApplyGravity(delta_time, GRAVITY);
	m_Physics.ApplyDamping(delta_time, HORIZONTAL_DAMPING_RATE);

	const DirectX::XMFLOAT3 delta = m_Physics.Integrate(delta_time);
	GetPlayer()->AddPosition(delta);

	if (delta_time > 0.0f && m_Physics.GetVelocity().y <= 0.0f && GetPlayer()->GetPosition().y <= GROUND_Y)
	{
		Transform landed_transform = GetPlayer()->GetTransform();
		landed_transform.Position.y = GROUND_Y;
		GetPlayer()->SetTransform(landed_transform);

		m_Physics.SetVelocity({});
		GetPlayer()->ChangeState(PlayerState::eID::Idle);
	}
}

} // namespace PlayerState
