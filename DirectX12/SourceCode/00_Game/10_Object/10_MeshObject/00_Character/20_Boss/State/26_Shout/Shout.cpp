#include "Shout.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_GameLoop/Time/Time.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace BossState {
	Shout::Shout(Boss* pOwner) noexcept : BossStateBase{pOwner} {}

	void Shout::SelectClip()
	{
		const char* clips[] = {"boss_beem1", "boss_beem2", "Anims_3"};
		BeginAttackClip(clips[m_Phase]);
		const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
		if (!std::isfinite(duration) || duration <= 0.0f) { throw std::runtime_error("Shout clip is unavailable."); }
		m_PhaseDuration = duration / (m_Phase == 1 ? 1.0f : 1.5f);
	}

	void Shout::Enter()
	{
		m_Phase = 0;
		m_Elapsed = 0.0f;
		GetBoss()->SetAttackColliderActive(false);
		if (DistanceSqToTargetXZ() > 1e-8f)
		{
			Transform transform = GetBoss()->GetTransform();
			transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg());
			GetBoss()->SetTransform(transform);
		}
		SelectClip();
	}

	void Shout::Update()
	{
		const float delta = GameTime::GetDeltaTime();
		if (!std::isfinite(delta) || delta <= 0.0f) { return; }
		m_Elapsed += delta;
		float shout_elapsed = -1.0f;
		float shout_duration = 1.0f;
		while (m_Elapsed >= m_PhaseDuration)
		{
			if (m_Phase == 1)
			{
				shout_elapsed = std::nextafter(m_PhaseDuration, 0.0f);
				shout_duration = m_PhaseDuration;
			}
			if (m_Phase == 2)
			{
				// 通過した押し出し区間は、衝突処理まで残す.
				if (shout_elapsed >= 0.0f) { break; }
				const bool target_in_range = DistanceSqToTargetXZ() <= GetBoss()->GetLoseRange() * GetBoss()->GetLoseRange();
				GetBoss()->ChangeState(target_in_range ? BossState::eID::Move : BossState::eID::Idle);
				return;
			}
			m_Elapsed -= m_PhaseDuration;
			++m_Phase;
			SelectClip();
		}
		if (m_Phase == 1)
		{
			shout_elapsed = m_Elapsed;
			shout_duration = m_PhaseDuration;
		}
		GetBoss()->SetShoutElapsed(shout_elapsed, shout_duration);
		const float speed = m_Phase == 1 ? 1.0f : 1.5f;
		GetBoss()->SetCurrentFrame(std::clamp(m_Elapsed * speed, 0.0f, GetBoss()->GetCurrentAnimationDurationSeconds()) * 30.0f);
	}

	void Shout::Exit()
	{
		GetBoss()->SetShoutElapsed(-1.0f, 1.0f);
		GetBoss()->SetAnimPlaybackSpeed(1.0f);
	}
}
