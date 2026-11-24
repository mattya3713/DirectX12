#include "Shout.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"

namespace BossState {
	// 初期化.
	Shout::Shout(Boss* pOwner) noexcept
		: BossStateBase		{ pOwner }
		, m_Phase			{ 0 }
		, m_Elapsed			{ 0.0f }
		, m_PhaseDuration	{ 0.0f }
	{
	}

	// 咆哮の予備動作を開始.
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
		GetBoss()->SetShoutWindupProgress(0.0f);
	}

	// 再生段階と押し出しの時刻を更新.
	void Shout::Update()
	{
		const float delta = GameTime::GetDeltaTime();
		if (!std::isfinite(delta) || delta <= 0.0f) { return; }
		m_Elapsed += delta;
		float shout_elapsed = -1.0f;
		float shout_duration = 1.0f;
		// 更新間に通過した段階を進め、咆哮の押し出し区間を保持.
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
		GetBoss()->SetShoutWindupProgress(m_Phase == 0 ? m_Elapsed / m_PhaseDuration : -1.0f);
		const float speed = m_Phase == 1 ? 1.0f : 1.5f;
		GetBoss()->SetCurrentFrame(std::clamp(m_Elapsed * speed, 0.0f, GetBoss()->GetCurrentAnimationDurationSeconds()) * 30.0f);
	}

	// 押し出し状態と再生速度を戻す.
	void Shout::Exit()
	{
		GetBoss()->SetShoutElapsed(-1.0f, 1.0f);
		GetBoss()->SetShoutWindupProgress(-1.0f);
		GetBoss()->SetAnimPlaybackSpeed(1.0f);
	}
	// 現在の段階に応じてクリップと所要時間を設定.
	void Shout::SelectClip()
	{
		const char* clips[] = {"boss_beem1", "boss_beem2", "Anims_3"};
		BeginAttackClip(clips[m_Phase]);
		const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
		if (!std::isfinite(duration) || duration <= 0.0f) { throw std::runtime_error("Shout clip is unavailable."); }
		m_PhaseDuration = duration / (m_Phase == 1 ? 1.0f : 1.5f);
	}

} // namespace BossState
