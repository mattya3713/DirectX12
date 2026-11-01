#include "Attack.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_GameLoop/Time/Time.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossRootMotion.h"

#include <array>

namespace {
	constexpr float SPACE = 1.36f / 3.0f;
	constexpr float CHARGE_SPEED = 1.3425f;
	constexpr float ATTACK_SPEED = 7.644f;
}

namespace BossState {

Attack::Attack(Boss* pOwner) noexcept
	: BossStateBase(pOwner)
{
}

void Attack::Enter()
{
	BeginAttackClip("boss_attack1");
	m_ElapsedTime = 0.0f;
	m_IsRecovering = false;
	m_LungeCaptured = false;
	const float angle = AngleToTargetDeg() * DirectX::XM_PI / 180.0f;
	m_BackstepDirection = { std::sin(angle), 0.0f, std::cos(angle) };
	GetBoss()->SetAttackColliderActive(false);
	GetBoss()->SetAttackAmount(CombatTuning::Get().Boss1Amount);
}

void Attack::Update()
{
	const float windup   = CombatTuning::Get().Boss1Windup;
	const float active   = CombatTuning::Get().Boss1Active;
	const float recovery = CombatTuning::Get().Boss1Recovery;

	const float delta_time = GameTime::GetDeltaTime();
	if (!std::isfinite(delta_time) || delta_time <= 0.0f) { return; }
	const float previous = m_ElapsedTime;
	const Transform frame_start=GetBoss()->GetTransform();
	GetBoss()->ClearAttackTrace();
	m_ElapsedTime += delta_time;
	const float lunge_start = windup * (0.8f / 0.874f);
	if (m_ElapsedTime < windup && DistanceSqToTargetXZ() > 1e-8f)
	{
		Transform transform = GetBoss()->GetTransform();
		transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg());
		GetBoss()->SetTransform(transform);
	}
	if (!m_LungeCaptured && m_ElapsedTime >= lunge_start)
	{
		const float angle = AngleToTargetDeg() * DirectX::XM_PI / 180.0f;
		m_LungeDirection = { std::sin(angle), 0.0f, std::cos(angle) };
		m_LungeCaptured = true;
	}
	const float backstep = LegacyBossRootMotion::Delta(previous, m_ElapsedTime, 0.0f,
		0.667f, -0.667f * 10.0f * 0.14f * SPACE, MyEasing::Type::Liner);
	const float lunge = LegacyBossRootMotion::Delta(previous, m_ElapsedTime, lunge_start,
		0.267f, 0.267f * 10.0f * SPACE, MyEasing::Type::InOutBack);
	GetBoss()->AddPosition({ m_BackstepDirection.x * backstep + m_LungeDirection.x * lunge, 0.0f,
		m_BackstepDirection.z * backstep + m_LungeDirection.z * lunge });

	float clip_time = m_ElapsedTime < windup ? m_ElapsedTime * CHARGE_SPEED :
		windup * CHARGE_SPEED + (m_ElapsedTime - windup) * ATTACK_SPEED;
	if (m_ElapsedTime >= windup + active)
	{
		if (!m_IsRecovering) { BeginAttackClip("boss_attack2"); m_IsRecovering = true; }
		const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
		clip_time = duration * std::clamp((m_ElapsedTime - windup - active) / (std::max)(recovery, 0.001f), 0.0f, 1.0f);
	}
	GetBoss()->SetCurrentFrame(std::clamp(clip_time, 0.0f, GetBoss()->GetCurrentAnimationDurationSeconds()) * 30.0f);
	const float cut_start=(std::max)(windup,windup+(2.25f-windup*CHARGE_SPEED)/ATTACK_SPEED);
	const float cut_end=(std::min)(windup+active,windup+(2.4333334f-windup*CHARGE_SPEED)/ATTACK_SPEED);
	bool trace_queued=false;
	if (cut_start<=cut_end && m_ElapsedTime>=cut_start && previous<cut_end)
	{
		const float first=(std::max)(previous,cut_start), last=(std::min)(m_ElapsedTime,cut_end);
		const float clip_first=windup*CHARGE_SPEED+(first-windup)*ATTACK_SPEED;
		const float clip_last=windup*CHARGE_SPEED+(last-windup)*ATTACK_SPEED;
		const std::size_t intervals=static_cast<std::size_t>(std::ceil((clip_last-clip_first)*240.0f));
		std::array<CapsuleCollider::SegmentSample,CapsuleCollider::MaximumTraceSamples> samples{};
		bool valid=intervals<samples.size();
		for (std::size_t index=0; valid && index<=intervals; ++index)
		{
			const float u=intervals>0 ? static_cast<float>(index)/static_cast<float>(intervals) : 0.0f;
			const float sample_clip=clip_first+(clip_last-clip_first)*u;
			const float sample_elapsed=std::clamp(windup+(sample_clip-windup*CHARGE_SPEED)/ATTACK_SPEED,first,last);
			const float sample_backstep=LegacyBossRootMotion::Delta(previous,sample_elapsed,0.0f,
				0.667f,-0.667f*10.0f*0.14f*SPACE,MyEasing::Type::Liner);
			const float sample_lunge=LegacyBossRootMotion::Delta(previous,sample_elapsed,lunge_start,
				0.267f,0.267f*10.0f*SPACE,MyEasing::Type::InOutBack);
			Transform owner_pose=GetBoss()->GetTransform();
			owner_pose.Position={frame_start.Position.x+m_BackstepDirection.x*sample_backstep+m_LungeDirection.x*sample_lunge,
				frame_start.Position.y,frame_start.Position.z+m_BackstepDirection.z*sample_backstep+m_LungeDirection.z*sample_lunge};
			const float fraction=std::clamp((sample_elapsed-previous)/delta_time,0.0f,1.0f);
			valid=GetBoss()->TrySampleBossSwordTraceSegment("boss_attack1",sample_clip,owner_pose,fraction,samples[index]);
		}
		if (valid) { trace_queued=GetBoss()->QueueBossSwordTrace({samples.data(),intervals+1}); }
	}
	GetBoss()->SetAttackColliderActive(trace_queued);

	// 同じtickで戻しまで跨いでも、剣の通過を一度判定してから遷移する.
	if (m_ElapsedTime >= windup + active + recovery && !trace_queued)
	{
		const bool target_in_range = DistanceSqToTargetXZ() <= GetBoss()->GetLoseRange() * GetBoss()->GetLoseRange();
		GetBoss()->ChangeState(target_in_range ? BossState::eID::Move : BossState::eID::Idle);
	}
}

void Attack::Exit()
{
	GetBoss()->SetAnimPlaybackSpeed(1.0f);
	GetBoss()->SetAttackColliderActive(false);
}

} // namespace BossState
