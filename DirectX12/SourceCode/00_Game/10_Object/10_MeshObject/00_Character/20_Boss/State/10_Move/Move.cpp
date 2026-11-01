#include "Move.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_GameLoop/Time/Time.h"
#include "99_Utility/Math/Random/Random.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossDecision.h"

namespace {
	bool IsFinite(const DirectX::XMFLOAT3& Position) noexcept
	{
		return std::isfinite(Position.x) && std::isfinite(Position.y) && std::isfinite(Position.z);
	}
}

namespace BossState {

Move::Move(Boss* pOwner) noexcept
	: BossStateBase(pOwner)
{
}

void Move::Enter()
{
	m_Phase = ePhase::Start;
	m_AttackDecisionElapsed = 0.0f;
	m_BaseAngle = 0.0f;
	m_RotationAngle = 0.0f;
	m_RotationDirection = 1.0f;
	GetBoss()->SetAttackColliderActive(false);
	PlayMovementClip("boss_walk1", false, 5.0f);
	FaceTarget();
}

void Move::PlayMovementClip(const char* Name, bool Loop, float Speed) const
{
	ApplyNamedClip(Name);
	GetBoss()->SetAnimationLooping(Loop);
	GetBoss()->SetAnimPlaybackSpeed(Speed);
}

bool Move::IsClipFinished() const
{
	const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
	const float seconds = GetBoss()->GetCurrentAnimationSeconds();
	return std::isfinite(duration) && duration > 0.0f && std::isfinite(seconds) && seconds >= duration;
}

void Move::FaceTarget() const
{
	if (!IsFinite(GetBoss()->GetPosition()) || !IsFinite(GetBoss()->GetTargetPos()) ||
		DistanceSqToTargetXZ() <= 1.0e-8f) { return; }
	Transform transform = GetBoss()->GetTransform();
	transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg());
	GetBoss()->SetTransform(transform);
}

void Move::Update()
{
	const float delta_time = GameTime::GetDeltaTime();
	Boss* p_boss = GetBoss();
	if (!std::isfinite(delta_time) || delta_time <= 0.0f || !IsFinite(p_boss->GetPosition()) ||
		!IsFinite(p_boss->GetTargetPos())) { return; }
	p_boss->SetAttackColliderActive(false);
	m_AttackDecisionElapsed = (std::min)(LegacyBossDecision::AttackDelay, m_AttackDecisionElapsed + delta_time);
	const auto position = p_boss->GetPosition();
	const auto target = p_boss->GetTargetPos();
	const double dx = static_cast<double>(target.x) - position.x;
	const double dz = static_cast<double>(target.z) - position.z;
	const double distance = std::hypot(dx, dz);

	switch (m_Phase)
	{
	case ePhase::Start:
		if (IsClipFinished())
		{
			m_Phase = ePhase::Run;
			PlayMovementClip("boss_walk2", true, 5.0f);
		}
		break;
	case ePhase::Run:
	{
		const double remaining = (std::max)(0.0, distance - LegacyBossDecision::StrafeRadius);
		const double travel = (std::min)(remaining, static_cast<double>(LegacyBossDecision::ApproachSpeed) * delta_time);
		if (distance > 0.0 && travel > 0.0)
		{
			p_boss->SetPosition({ static_cast<float>(position.x + dx * travel / distance), position.y,
				static_cast<float>(position.z + dz * travel / distance) });
		}
		if (remaining <= travel)
		{
			m_Phase = ePhase::Stop;
			PlayMovementClip("boss_walk3", false, 5.0f);
		}
		break;
	}
	case ePhase::Stop:
		if (IsClipFinished())
		{
			m_BaseAngle = distance > 0.0 ? static_cast<float>(std::atan2(-dx, -dz)) : 0.0f;
			m_RotationAngle = 0.0f;
			m_Phase = ePhase::Strafe;
			PlayMovementClip("boss_left_alignment1", true, 3.0f);
		}
		break;
	case ePhase::Strafe:
	{
		m_RotationAngle += 0.1f * delta_time * m_RotationDirection;
		if (std::fabs(m_RotationAngle) > DirectX::XM_PIDIV4)
		{
			m_RotationAngle = std::clamp(m_RotationAngle, -DirectX::XM_PIDIV4, DirectX::XM_PIDIV4);
			m_RotationDirection = -m_RotationDirection;
			PlayMovementClip(m_RotationDirection > 0.0f ? "boss_left_alignment1" : "boss_light_alignment", true, 3.0f);
		}
		const double angle = static_cast<double>(m_BaseAngle) + m_RotationAngle;
		const double blend = std::clamp(0.7 * delta_time, 0.0, 1.0);
		const double next_x = position.x + (target.x + std::sin(angle) * LegacyBossDecision::StrafeRadius - position.x) * blend;
		const double next_z = position.z + (target.z + std::cos(angle) * LegacyBossDecision::StrafeRadius - position.z) * blend;
		const double limit = (std::numeric_limits<float>::max)();
		if (std::isfinite(next_x) && std::isfinite(next_z) && std::abs(next_x) <= limit && std::abs(next_z) <= limit)
		{
			p_boss->SetPosition({ static_cast<float>(next_x), position.y, static_cast<float>(next_z) });
		}
		break;
	}
	}

	FaceTarget();
	// 旧版も開始クリップの終了を待たず、この時計で次の技を選ぶ.
	if (m_AttackDecisionElapsed >= LegacyBossDecision::AttackDelay)
	{
		const auto next = LegacyBossDecision::Select(DistanceToTargetXZ(), MyRand::GetRandomPercentage(0.0f, 1.0f));
		if (next != BossState::eID::None) { p_boss->ChangeState(next); }
	}
}

void Move::Exit()
{
	GetBoss()->SetAttackColliderActive(false);
	GetBoss()->SetAnimPlaybackSpeed(1.0f);
}

} // namespace BossState
