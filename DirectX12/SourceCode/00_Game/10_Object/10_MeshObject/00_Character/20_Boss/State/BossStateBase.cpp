#include "BossStateBase.h"

#include <algorithm>
#include <cmath>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"

// 初期化.
BossStateBase::BossStateBase(Boss* pOwner) noexcept
	: StateBase<Boss> ( pOwner )
{
}

// 名前を指定してアニメーションを再生.
void BossStateBase::ApplyNamedClip(const char* ClipName) const
{
	GetBoss()->PlayNamedClip(ClipName);
}

// 攻撃アニメーションを手動再生用に初期化.
void BossStateBase::BeginAttackClip(const char* ClipName) const
{
	ApplyNamedClip(ClipName);
	GetBoss()->SetAnimationLooping(false);
	GetBoss()->SetAnimPlaybackSpeed(0.0f);
	GetBoss()->SetCurrentFrame(0.0f);
}

// 攻撃の進行時間に合わせてアニメーションを進める.
void BossStateBase::DriveAttackAnimation(float Elapsed, float Windup, float Active, float Recovery, float CueStart, float CueEnd) const
{
	const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
	if (!std::isfinite(duration) || duration <= 0.0f || Windup <= 0.0f || Active <= 0.0f || Recovery <= 0.0f) { return; }
	const float start = std::clamp(CueStart, 0.0f, duration);
	const float end = std::clamp(CueEnd, start, duration);
	float seconds = 0.0f;
	// 予備動作・攻撃・後隙に対応する再生時刻を求める.
	if (Elapsed < Windup) { seconds = start * std::clamp(Elapsed / Windup, 0.0f, 1.0f); }
	else if (Elapsed < Windup + Active) { seconds = start + (end - start) * ((Elapsed - Windup) / Active); }
	else { seconds = end + (duration - end) * std::clamp((Elapsed - Windup - Active) / Recovery, 0.0f, 1.0f); }
	// 判定窓と同じ時間で再生し、秒を30fpsのフレームへ換算.
	GetBoss()->SetCurrentFrame(seconds * 30.0f);
}

// ターゲットまでの水平距離の2乗を算出.
float BossStateBase::DistanceSqToTargetXZ() const noexcept
{
	const DirectX::XMFLOAT3& self_pos   = m_pOwner->GetPosition();
	const DirectX::XMFLOAT3& target_pos = m_pOwner->GetTargetPos();

	const float dx = target_pos.x - self_pos.x;
	const float dz = target_pos.z - self_pos.z;

	return dx * dx + dz * dz;
}

// ターゲットまでの水平距離を算出.
float BossStateBase::DistanceToTargetXZ() const noexcept
{
	return std::sqrtf(DistanceSqToTargetXZ());
}

// ターゲットへ向く角度を算出.
float BossStateBase::AngleToTargetDeg() const noexcept
{
	const DirectX::XMFLOAT3& self_pos   = m_pOwner->GetPosition();
	const DirectX::XMFLOAT3& target_pos = m_pOwner->GetTargetPos();

	const float dx = target_pos.x - self_pos.x;
	const float dz = target_pos.z - self_pos.z;

	// +Zを正面とする角度を度へ変換.
	return std::atan2f(dx, dz) * (180.0f / DirectX::XM_PI);
}
