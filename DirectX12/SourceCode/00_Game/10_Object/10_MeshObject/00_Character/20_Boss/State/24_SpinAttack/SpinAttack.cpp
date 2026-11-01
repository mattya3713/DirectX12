#include "SpinAttack.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_GameLoop/Time/Time.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossRootMotion.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossSpin.h"

namespace {
	constexpr float SPACE = 1.36f / 3.0f;
}

namespace BossState {

	SpinAttack::SpinAttack(Boss* pOwner) noexcept
		: BossStateBase(pOwner)
	{
	}

	void SpinAttack::Enter()
	{
		BeginAttackClip("boss_spin_attack1");
		m_ElapsedTime = 0.0f;
		m_ClipPhase = 0;
		for (unsigned int index = 0; index < 2; ++index)
		{
			m_LungeDirections[index] = {};
			m_LungeDistances[index] = 0.0f;
			m_LungeCaptured[index] = false;
			m_WindowIds[index] = 0;
		}
		GetBoss()->SetAttackColliderActive(false);
		GetBoss()->SetAttackAmount(CombatTuning::Get().SpinAmount);
	}

	void SpinAttack::Update()
	{
		const float windup   = CombatTuning::Get().SpinWindup;
		const float active   = CombatTuning::Get().SpinActive;
		const float recovery = CombatTuning::Get().SpinRecovery;

		const float delta_time = GameTime::GetDeltaTime();
		if (!std::isfinite(delta_time) || delta_time <= 0.0f) { return; }
		const float previous = m_ElapsedTime;
		const Transform frame_start = GetBoss()->GetTransform();
		GetBoss()->ClearAttackTrace();
		m_ElapsedTime += delta_time;
		if (DistanceSqToTargetXZ() > 1e-8f)
		{
			Transform transform = GetBoss()->GetTransform();
			transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg());
			GetBoss()->SetTransform(transform);
		}
		const float starts[2] = { (std::max)(0.0f, windup - 0.041f), windup + active * (1.359f / 2.778f) };
		for (unsigned int index = 0; index < 2; ++index)
		{
			if (!m_LungeCaptured[index] && m_ElapsedTime >= starts[index])
			{
				const float angle = AngleToTargetDeg() * DirectX::XM_PI / 180.0f;
				m_LungeDirections[index] = { std::sin(angle), 0.0f, std::cos(angle) };
				const float travel = 0.667f * 10.0f * (index == 0 ? 3.0f : 1.0f) * SPACE;
				m_LungeDistances[index] = (std::min)(travel, DistanceToTargetXZ());
				m_LungeCaptured[index] = true;
			}
			const float travel = LegacyBossRootMotion::Delta(previous, m_ElapsedTime, starts[index],
				0.667f, m_LungeDistances[index], MyEasing::Type::InOutSine);
			GetBoss()->AddPosition({ m_LungeDirections[index].x * travel, 0.0f, m_LungeDirections[index].z * travel });
		}
		const float blend_duration = std::clamp(windup, 0.0f, 0.2f);
		const unsigned int phase = m_ElapsedTime < windup - blend_duration ? 0u : (m_ElapsedTime < windup + active ? 1u : 2u);
		if (phase != m_ClipPhase)
		{
			// 判定が出る前に構えをつなぎ、振り出しをブレンドで遅らせない.
			if (phase == 1) { GetBoss()->SetNextAnimationBlendDuration(blend_duration); }
			BeginAttackClip(phase == 1 ? "boss_spin_attack2" : "boss_spin_attack3");
			if (phase == 1 && blend_duration == 0.0f) { GetBoss()->ClearAnimationCrossFade(); }
			m_ClipPhase = phase;
		}
		float clip_time = m_ElapsedTime * 1.5f;
		if (phase == 1) { clip_time = (std::max)(0.0f, m_ElapsedTime - windup) * (2.778f / (std::max)(active, 0.001f)) * 1.5f; }
		else if (phase == 2)
		{
			clip_time = GetBoss()->GetCurrentAnimationDurationSeconds() *
				std::clamp((m_ElapsedTime - windup - active) / (std::max)(recovery, 0.001f), 0.0f, 1.0f);
		}
		GetBoss()->SetCurrentFrame(std::clamp(clip_time, 0.0f, GetBoss()->GetCurrentAnimationDurationSeconds()) * 30.0f);
		std::array<LegacyBossSpin::TimeSample, CapsuleCollider::MaximumTraceSamples> times{};
		std::array<CapsuleCollider::SegmentSample, CapsuleCollider::MaximumTraceSamples> samples{};
		std::size_t count = 0;
		bool trace_queued = false;
		if (LegacyBossSpin::BuildTimeSamples(previous, m_ElapsedTime, windup, active, times, count) && count > 0)
		{
			for (std::size_t index = 0; index < count; ++index)
			{
				const LegacyBossSpin::TimeSample& time = times[index];
				std::uint32_t& id = m_WindowIds[time.WindowIndex];
				if (id == 0) { id = GetBoss()->BeginBossSpinTraceWindow(); }
				DirectX::XMFLOAT3 center = frame_start.Position;
				for (unsigned int lunge = 0; lunge < 2; ++lunge)
				{
					const float travel = LegacyBossRootMotion::Delta(previous, time.Elapsed, starts[lunge],
						0.667f, m_LungeDistances[lunge], MyEasing::Type::InOutSine);
					center.x += m_LungeDirections[lunge].x * travel;
					center.z += m_LungeDirections[lunge].z * travel;
				}
				samples[index] = LegacyBossSpin::Segment(center, time.FrameFraction, id);
			}
			trace_queued = GetBoss()->QueueBossSpinTrace({samples.data(), count});
		}
		GetBoss()->SetAttackColliderActive(trace_queued);

		if (m_ElapsedTime >= windup + active + recovery && !trace_queued)
		{
			const bool target_in_range = DistanceSqToTargetXZ() <= GetBoss()->GetLoseRange() * GetBoss()->GetLoseRange();
			GetBoss()->ChangeState(target_in_range ? BossState::eID::Move : BossState::eID::Idle);
		}
	}

	void SpinAttack::Exit()
	{
		GetBoss()->SetAnimPlaybackSpeed(1.0f);
		GetBoss()->SetAttackColliderActive(false);
	}

} // namespace BossState
