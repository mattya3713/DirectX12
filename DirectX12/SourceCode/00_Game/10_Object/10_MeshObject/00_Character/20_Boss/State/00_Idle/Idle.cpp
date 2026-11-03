#include "Idle.h"

#include <cmath>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"

namespace BossState {

// 初期化.
Idle::Idle(Boss* pOwner) noexcept
	: BossStateBase ( pOwner )
{
}

// 待機開始.
void Idle::Enter()
{
	ApplyNamedClip("boss_idle");
	GetBoss()->SetAnimationLooping(true);
	GetBoss()->SetAnimPlaybackSpeed(25.0f);
	GetBoss()->SetAttackColliderActive(false);
}

// ターゲットへ向き直り移動へ遷移.
void Idle::Update()
{
	// 生存中で、両者の座標が有効な場合だけ進める.
	const auto position = GetBoss()->GetPosition();
	const auto target = GetBoss()->GetTargetPos();
	if (!GetBoss()->GetHealth().IsAlive() || !std::isfinite(position.x) || !std::isfinite(position.y) ||
		!std::isfinite(position.z) || !std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(target.z)) { return; }
	if (DistanceSqToTargetXZ() > 1.0e-8f)
	{
		Transform transform = GetBoss()->GetTransform();
		transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg());
		GetBoss()->SetTransform(transform);
	}
	GetBoss()->ChangeState(BossState::eID::Move);
}

} // namespace BossState
