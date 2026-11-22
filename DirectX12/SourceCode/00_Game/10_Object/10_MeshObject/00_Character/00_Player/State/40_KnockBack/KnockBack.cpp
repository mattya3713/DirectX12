#include "KnockBack.h"

#include <algorithm>
#include <cmath>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"

namespace {
	constexpr float LIFT_PER_SCALE        = 1.0f / 3.0f;  // 旧版の被弾開始高さをモデル倍率1に換算.
	constexpr float GRAVITY_PER_SCALE     = 24.5f / 3.0f; // 旧版の重力加速度をモデル倍率1に換算.
	constexpr float DAMPING_PER_STEP      = 0.99f;        // 旧版の1更新あたりの速度減衰.
	constexpr float LEGACY_UPDATE_RATE    = 60.0f;        // 減衰換算の基準更新頻度(Hz).
	constexpr float GROUND_Y              = 0.0f;         // 地面の高さ(着地判定).
	constexpr float ENTRY_BLEND_DURATION  = 0.08f;        // 被弾開始時のブレンド時間(秒).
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
	Player* p_player = GetPlayer();
	p_player->SetNextAnimationBlendDuration(ENTRY_BLEND_DURATION);
	ApplyNamedClip("dual_sword_ue_hit_fk_v1");
	p_player->SetAnimationLooping(false);

	// 被弾したフレームから浮かせ、空中での追撃では高度を下げない.
	DirectX::XMFLOAT3 position = p_player->GetPosition();
	const float lift = LIFT_PER_SCALE * std::fabs(p_player->GetTransform().Scale.y);
	position.y = std::max(position.y, GROUND_Y + lift);
	p_player->SetPosition(position);
	m_Physics.SetVelocity(p_player->GetKnockBackVelocity());

	// 後方へのけぞる間は被弾時の正面を保つ.
	p_player->SetMoveVec({}, PlayerAccess::MovementKey{});
}

// 吹き飛びを進め、着地したら待機へ戻る.
void KnockBack::LateUpdate()
{
	const float delta_time = GameTime::GetDeltaTime();
	if (delta_time <= 0.0f) { return; }

	// 旧版と同じく、重力を加えた後で水平方向と上下の速度を減衰.
	Player* p_player = GetPlayer();
	const float gravity = GRAVITY_PER_SCALE * std::fabs(p_player->GetTransform().Scale.y);
	m_Physics.ApplyGravity(delta_time, gravity);
	const float damping = std::pow(DAMPING_PER_STEP, delta_time * LEGACY_UPDATE_RATE);
	const DirectX::XMFLOAT3 velocity = m_Physics.GetVelocity();
	m_Physics.SetVelocity({ velocity.x * damping, velocity.y * damping, velocity.z * damping });

	p_player->AddPosition(m_Physics.Integrate(delta_time));

	// 下降中に床へ達したら待機へ戻る.
	if (m_Physics.GetVelocity().y <= 0.0f && p_player->GetPosition().y <= GROUND_Y)
	{
		DirectX::XMFLOAT3 position = p_player->GetPosition();
		position.y = GROUND_Y;
		p_player->SetPosition(position);

		m_Physics.SetVelocity({});
		p_player->ChangeState(PlayerState::eID::Idle);
	}
}

} // namespace PlayerState
