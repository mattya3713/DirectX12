#include "BossStateBase.h"

#include <cmath>
#include <algorithm>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"

BossStateBase::BossStateBase(Boss* pOwner) noexcept
	: StateBase<Boss>(pOwner)
{
}

void BossStateBase::ApplyNamedClip(const char* ClipName) const
{
	GetBoss()->PlayNamedClip(ClipName);
}

void BossStateBase::BeginAttackClip(const char* ClipName) const
{
	ApplyNamedClip(ClipName);
	GetBoss()->SetAnimationLooping(false);
	GetBoss()->SetAnimPlaybackSpeed(0.0f);
	GetBoss()->SetCurrentFrame(0.0f);
}

void BossStateBase::DriveAttackAnimation(float Elapsed, float Windup, float Active, float Recovery, float CueStart, float CueEnd) const
{
	const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
	if (!std::isfinite(duration) || duration <= 0.0f || Windup <= 0.0f || Active <= 0.0f || Recovery <= 0.0f) { return; }
	const float start = std::clamp(CueStart, 0.0f, duration);
	const float end = std::clamp(CueEnd, start, duration);
	float seconds = 0.0f;
	if (Elapsed < Windup) { seconds = start * std::clamp(Elapsed / Windup, 0.0f, 1.0f); }
	else if (Elapsed < Windup + Active) { seconds = start + (end - start) * ((Elapsed - Windup) / Active); }
	else { seconds = end + (duration - end) * std::clamp((Elapsed - Windup - Active) / Recovery, 0.0f, 1.0f); }
	// 判定窓と同じ時計で、描画される振りの区間へ進める.
	GetBoss()->SetCurrentFrame(seconds * 30.0f);
}

float BossStateBase::DistanceSqToTargetXZ() const noexcept
{
	const DirectX::XMFLOAT3& self_pos   = m_pOwner->GetPosition();
	const DirectX::XMFLOAT3& target_pos = m_pOwner->GetTargetPos();

	const float dx = target_pos.x - self_pos.x;
	const float dz = target_pos.z - self_pos.z;

	return dx * dx + dz * dz;
}

float BossStateBase::DistanceToTargetXZ() const noexcept
{
	return std::sqrtf(DistanceSqToTargetXZ());
}

float BossStateBase::AngleToTargetDeg() const noexcept
{
	const DirectX::XMFLOAT3& self_pos   = m_pOwner->GetPosition();
	const DirectX::XMFLOAT3& target_pos = m_pOwner->GetTargetPos();

	const float dx = target_pos.x - self_pos.x;
	const float dz = target_pos.z - self_pos.z;

	// atan2f(x, z): 0度 = +Z軸方向(前方)を正面とする(PlayerStateBaseと同じ規約).
	return std::atan2f(dx, dz) * (180.0f / DirectX::XM_PI);
}
