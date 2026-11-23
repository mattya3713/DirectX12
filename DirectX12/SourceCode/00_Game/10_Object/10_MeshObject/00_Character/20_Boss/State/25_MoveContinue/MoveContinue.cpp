#include "MoveContinue.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"

namespace {
	constexpr float SPACE = 1.36f / 3.0f;
	constexpr float APPROACH_SPEED = 10.0f * SPACE;
	constexpr float STRAFE_RADIUS = 20.0f * SPACE;
	constexpr double DURATION = 5.0;
	constexpr float WALK_SPEED = 5.0f; // 接近クリップの再生速度.
	constexpr float STRAFE_SPEED = 3.0f; // 回り込みクリップの再生速度.
	constexpr float STRAFE_ANGLE_RATE = 0.4f; // 回り込みの角速度(ラジアン/秒).
	constexpr double STRAFE_BLEND = 0.7; // 円軌道へ寄せる補間率.
	constexpr double POSITION_LIMIT{ (std::numeric_limits<float>::max)() }; // 座標をfloatへ戻す際の上限.

	// 座標が有限か.
	bool IsFinite(const DirectX::XMFLOAT3& Position) noexcept
	{
		return std::isfinite(Position.x) && std::isfinite(Position.y) && std::isfinite(Position.z);
	}
}

namespace BossState {

// 初期化.
MoveContinue::MoveContinue(Boss* pOwner) noexcept
	: BossStateBase			( pOwner )
	, m_Phase				{ ePhase::Start }
	, m_ElapsedTime			{ 0.0 }
	, m_BaseAngle			{ 0.0f }
	, m_RotationAngle		{ 0.0f }
	, m_RotationDirection	{ 1.0f }
{
}

// 接近の準備.
void MoveContinue::Enter()
{
	m_Phase = ePhase::Start;
	m_ElapsedTime = 0.0;
	m_BaseAngle = 0.0f;
	m_RotationAngle = 0.0f;
	m_RotationDirection = 1.0f;
	Boss* p_boss = GetBoss();
	if (!p_boss) { return; }
	p_boss->SetAttackColliderActive(false);
	PlayMovementClip("boss_walk2", true, WALK_SPEED);
	p_boss->SkipNextAnimationAdvance();
	FaceTarget();
}

// 接近と回り込みの更新.
void MoveContinue::Update()
{
	Boss* p_boss = GetBoss();
	if (!p_boss) { return; }
	p_boss->SetAttackColliderActive(false);
	const float delta_time = GameTime::GetDeltaTime();
	if (!std::isfinite(delta_time) || delta_time <= 0.0f) { return; }
	// 継続時間を過ぎたら通常移動へ戻る.
	m_ElapsedTime = (std::min)(DURATION, m_ElapsedTime + static_cast<double>(delta_time));
	if (m_ElapsedTime >= DURATION)
	{
		p_boss->ChangeState(BossState::eID::Move);
		return;
	}

	// 相手との水平距離を算出.
	const DirectX::XMFLOAT3 position = p_boss->GetPosition();
	const DirectX::XMFLOAT3 target = p_boss->GetTargetPos();
	if (!IsFinite(position) || !IsFinite(target)) { return; }
	const double dx = static_cast<double>(target.x) - position.x;
	const double dz = static_cast<double>(target.z) - position.z;
	const double distance = std::hypot(dx, dz);
	if (!std::isfinite(distance)) { return; }

	switch (m_Phase)
	{
	case ePhase::Start:
		m_Phase = ePhase::Run;
		break;
	case ePhase::Run:
	{
		// 回り込みの半径まで接近.
		const double remaining = (std::max)(0.0, distance - STRAFE_RADIUS);
		const double travel = (std::min)(remaining, static_cast<double>(APPROACH_SPEED) * delta_time);
		if (distance > 0.0 && travel > 0.0)
		{
			const double fraction = travel / distance;
			p_boss->SetPosition({ static_cast<float>(position.x + dx * fraction), position.y,
				static_cast<float>(position.z + dz * fraction) });
		}
		if (remaining <= travel)
		{
			m_Phase = ePhase::Stop;
			PlayMovementClip("boss_walk3", false, WALK_SPEED);
		}
		break;
	}
	case ePhase::Stop:
	{
		const float duration = p_boss->GetCurrentAnimationDurationSeconds();
		const float seconds = p_boss->GetCurrentAnimationSeconds();
		// 未準備のクリップは完了扱いにしない.
		if (std::isfinite(duration) && duration > 0.0f && std::isfinite(seconds) && seconds >= duration)
		{
			m_BaseAngle = distance > 0.0 ? static_cast<float>(std::atan2(-dx, -dz)) : 0.0f;
			m_RotationAngle = 0.0f;
			m_Phase = ePhase::Strafe;
			PlayMovementClip(m_RotationDirection > 0.0f ? "boss_left_alignment1" : "boss_light_alignment", true, STRAFE_SPEED);
		}
		break;
	}
	case ePhase::Strafe:
	{
		// 左右45度の範囲で回り込む.
		m_RotationAngle += STRAFE_ANGLE_RATE * delta_time * m_RotationDirection;
		if (std::fabs(m_RotationAngle) >= DirectX::XM_PIDIV4)
		{
			m_RotationAngle = std::clamp(m_RotationAngle, -DirectX::XM_PIDIV4, DirectX::XM_PIDIV4);
			m_RotationDirection = -m_RotationDirection;
			PlayMovementClip(m_RotationDirection > 0.0f ? "boss_left_alignment1" : "boss_light_alignment", true, STRAFE_SPEED);
		}
		const double angle = static_cast<double>(m_BaseAngle) + m_RotationAngle;
		const double ideal_x = static_cast<double>(target.x) + std::sin(angle) * STRAFE_RADIUS;
		const double ideal_z = static_cast<double>(target.z) + std::cos(angle) * STRAFE_RADIUS;
		const double blend = std::clamp(STRAFE_BLEND * delta_time, 0.0, 1.0);
		const double next_x = static_cast<double>(position.x) + (ideal_x - position.x) * blend;
		const double next_z = static_cast<double>(position.z) + (ideal_z - position.z) * blend;
		if (std::isfinite(next_x) && std::isfinite(next_z) && std::abs(next_x) <= POSITION_LIMIT && std::abs(next_z) <= POSITION_LIMIT)
		{
			p_boss->SetPosition({ static_cast<float>(next_x), position.y, static_cast<float>(next_z) });
		}
		break;
	}
	case ePhase::_MAX:
		break;
	}
	FaceTarget();
}

// 攻撃判定と再生速度を戻す.
void MoveContinue::Exit()
{
	if (Boss* p_boss = GetBoss())
	{
		p_boss->SetAttackColliderActive(false);
		p_boss->SetAnimPlaybackSpeed(1.0f);
	}
}

// 移動モーションの再生.
void MoveContinue::PlayMovementClip(const char* ClipName, bool Loop, float Speed) const
{
	ApplyNamedClip(ClipName);
	GetBoss()->SetAnimationLooping(Loop);
	GetBoss()->SetAnimPlaybackSpeed(Speed);
}

// 相手へ正対.
void MoveContinue::FaceTarget() const
{
	Boss* p_boss = GetBoss();
	if (!p_boss || !IsFinite(p_boss->GetPosition()) || !IsFinite(p_boss->GetTargetPos()) ||
		!std::isfinite(p_boss->GetTransform().Rotation.y)) { return; }
	const float delta_time = GameTime::GetDeltaTime();
	if (!std::isfinite(delta_time) || delta_time <= 0.0f) { return; }
	const auto& position = p_boss->GetPosition();
	const auto& target = p_boss->GetTargetPos();
	if (position.x == target.x && position.z == target.z) { return; }
	const float angle = AngleToTargetDeg();
	if (!std::isfinite(angle)) { return; }
	// 局所スロー中も、そのtickでターゲットへ正対する.
	const double speed = (std::min)(360.0 / static_cast<double>(delta_time),
		static_cast<double>((std::numeric_limits<float>::max)()));
	p_boss->RotateToTarget(angle, static_cast<float>(speed));
}

} // namespace BossState
