#include "KnockBack.h"

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"

namespace {
	constexpr float GRAVITY                    = 20.0f; // 重力加速度(単位/秒^2).
	constexpr float HORIZONTAL_DAMPING_RATE    = 1.5f;  // 水平速度の減衰率(指数/秒. フレームレート非依存).
	constexpr float GROUND_Y                   = 0.0f;  // 地面の高さ(着地判定).
	constexpr float ENTRY_BLEND_DURATION       = 0.08f; // 被弾開始時のブレンド時間(秒).
}

namespace PlayerState {

// 初期化.
KnockBack::KnockBack(Player* pOwner) noexcept
	: PlayerStateBase	( pOwner )
	, m_Physics			{}
{
}

// 被弾モーションと吹き飛びを開始.
void KnockBack::Enter()
{
	GetPlayer()->SetNextAnimationBlendDuration(ENTRY_BLEND_DURATION);
	ApplyNamedClip("dual_sword_ue_hit_fk_v1");
	GetPlayer()->SetAnimationLooping(false);

	// 被弾時に算出した初速を引き継ぐ.
	m_Physics.SetVelocity(GetPlayer()->GetKnockBackVelocity());

	// 後方へのけぞる間は被弾時の正面を保つ.
	GetPlayer()->SetMoveVec({}, PlayerAccess::MovementKey{});
}

// 吹き飛びを進め、着地したら待機へ戻る.
void KnockBack::LateUpdate()
{
	const float delta_time = GameTime::GetDeltaTime();

	// 重力と水平減衰を反映して移動.
	m_Physics.ApplyGravity(delta_time, GRAVITY);
	m_Physics.ApplyDamping(delta_time, HORIZONTAL_DAMPING_RATE);

	const DirectX::XMFLOAT3 delta = m_Physics.Integrate(delta_time);
	GetPlayer()->AddPosition(delta);

	// 停止中や上昇中は着地扱いにしない.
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
