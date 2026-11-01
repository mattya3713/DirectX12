#include "Throwing.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_GameLoop/Time/Time.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace BossState {

Throwing::Throwing(Boss* pOwner) noexcept : BossStateBase{pOwner} {}

void Throwing::SelectClip(const char* Name)
{
	BeginAttackClip(Name);
	m_Elapsed = 0.0f;
	const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
	if (!std::isfinite(duration) || duration <= 0.0f) { throw std::runtime_error("Throwing clip unavailable"); }
}

void Throwing::Enter()
{
	GetBoss()->SetAttackColliderActive(false);
	Transform transform = GetBoss()->GetTransform();
	if (DistanceSqToTargetXZ() > 0.0001f) { transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg()); }
	GetBoss()->SetTransform(transform);
	m_Phase = Phase::Charge;
	m_Launched = false;
	SelectClip("boss_beem1");
}

void Throwing::Update()
{
	const float delta = GameTime::GetDeltaTime();
	if (!std::isfinite(delta) || delta <= 0.0f) { return; }
	if (m_Phase == Phase::Throw && !m_Launched) {
		if (!GetBoss()->LaunchSnowball()) { return; }
		m_Launched = true;
	}
	m_Elapsed += delta;
	const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
	GetBoss()->SetCurrentFrame((std::min)(m_Elapsed*2.0f, duration)*30.0f);
	if (m_Elapsed < duration/2.0f) { return; }
	switch (m_Phase) {
	case Phase::Charge:
		m_Phase = Phase::Throw;
		SelectClip("boss_beem2");
		break;
	case Phase::Throw:
		m_Phase = Phase::Recovery;
		SelectClip("Anims_3");
		break;
	case Phase::Recovery:
		GetBoss()->ChangeState(BossState::eID::Idle);
		return;
	}
}

void Throwing::Exit()
{
	GetBoss()->SetAttackColliderActive(false);
	GetBoss()->SetAnimPlaybackSpeed(1.0f);
}

}
