#include "Attack.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "10_Ggraphic/20_Render/Particle/ParticleSystem.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossRootMotion.h"

namespace {
	constexpr float SPACE        = 1.36f / 3.0f; // 旧版からの距離換算倍率.
	constexpr float CHARGE_SPEED = 1.3425f;      // 予備動作の再生速度.
	constexpr float ATTACK_SPEED = 7.644f;       // 斬り出しと振り抜きの再生速度.
	constexpr float READABLE_CUT_START{ 2.05f }; // 刀が受け手へ近づく区間を読みやすくする.
	constexpr float READABLE_CUT_END{ 2.4333334f };
	constexpr float READABLE_CUT_SPEED{ 3.6f };
	constexpr float LUNGE_DURATION{ 0.267f }; // 踏み込みは前進だけで滑らかに加減速する.
	constexpr float LUNGE_DISTANCE{ LUNGE_DURATION * 10.0f * SPACE };
}

namespace BossState {

// 初期化.
Attack::Attack(Boss* pOwner) noexcept
	: BossStateBase			( pOwner )
	, m_ElapsedTime			{ 0.0f }
	, m_BackstepDirection	{}
	, m_LungeDirection		{}
	, m_IsLungeCaptured		{ false }
	, m_IsRecovering		{ false }
{
}

// 後退から踏み込む攻撃を開始.
void Attack::Enter()
{
	BeginAttackClip("boss_attack1");
	m_ElapsedTime = 0.0f;
	m_IsRecovering = false;
	m_IsLungeCaptured = false;
	const float angle = AngleToTargetDeg() * DirectX::XM_PI / 180.0f;
	m_BackstepDirection = { std::sin(angle), 0.0f, std::cos(angle) };
	GetBoss()->SetAttackColliderActive(false);
	GetBoss()->SetAttackAmount(CombatTuning::Get().Boss1Amount);
}

// 攻撃の移動・再生時刻・剣の通過判定を更新.
void Attack::Update()
{
	const float windup   = CombatTuning::Get().Boss1Windup;
	const float active   = CombatTuning::Get().Boss1Active;
	const float recovery = CombatTuning::Get().Boss1Recovery;

	const float delta_time = GameTime::GetDeltaTime();
	if (!std::isfinite(delta_time) || delta_time <= 0.0f) { return; }
	const float previous = m_ElapsedTime;
	const Transform frame_start = GetBoss()->GetTransform();
	GetBoss()->ClearAttackTrace();
	m_ElapsedTime += delta_time;
	const float lunge_start = windup * (0.8f / 0.874f);
	if (m_ElapsedTime < windup && DistanceSqToTargetXZ() > 1e-8f)
	{
		Transform transform = GetBoss()->GetTransform();
		transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg());
		GetBoss()->SetTransform(transform);
	}
	// 踏み込み開始時に方向を固定し、その後は追尾しない.
	if (!m_IsLungeCaptured && m_ElapsedTime >= lunge_start)
	{
		const float angle = AngleToTargetDeg() * DirectX::XM_PI / 180.0f;
		m_LungeDirection = { std::sin(angle), 0.0f, std::cos(angle) };
		m_IsLungeCaptured = true;
	}
	// この更新で進む後退量と踏み込み量を加算.
	const float backstep = LegacyBossRootMotion::Delta(previous, m_ElapsedTime, 0.0f,
		0.667f, -0.667f * 10.0f * 0.14f * SPACE, MyEasing::Type::Liner);
	const float lunge = LegacyBossRootMotion::Delta(previous, m_ElapsedTime, lunge_start,
		LUNGE_DURATION, LUNGE_DISTANCE, MyEasing::Type::InOutSine);
	GetBoss()->AddPosition({ m_BackstepDirection.x * backstep + m_LungeDirection.x * lunge, 0.0f,
		m_BackstepDirection.z * backstep + m_LungeDirection.z * lunge });

	// 予備動作と攻撃を再生し、有効時間を過ぎたら後隙へ切り替える.
	const float charge_clip{ windup * CHARGE_SPEED };
	const float slow_start_clip{ (std::max)(charge_clip, READABLE_CUT_START) };
	const float slow_end_clip{ (std::max)(slow_start_clip, READABLE_CUT_END) };
	const float slow_start{ windup + (slow_start_clip - charge_clip) / ATTACK_SPEED };
	const float slow_end{ slow_start + (slow_end_clip - slow_start_clip) / READABLE_CUT_SPEED };
	// 表示と判定は同じ再生時計を使い、速度が変わる境界をまたぐ場合も時刻を逆算する.
	const auto clip_at = [&](float Elapsed) noexcept {
		if (Elapsed < windup) { return Elapsed * CHARGE_SPEED; }
		if (Elapsed < slow_start) { return charge_clip + (Elapsed - windup) * ATTACK_SPEED; }
		if (Elapsed < slow_end) { return slow_start_clip + (Elapsed - slow_start) * READABLE_CUT_SPEED; }
		return slow_end_clip + (Elapsed - slow_end) * ATTACK_SPEED;
	};
	const auto time_at = [&](float Clip) noexcept {
		if (Clip < slow_start_clip) { return windup + (Clip - charge_clip) / ATTACK_SPEED; }
		if (Clip < slow_end_clip) { return slow_start + (Clip - slow_start_clip) / READABLE_CUT_SPEED; }
		return slow_end + (Clip - slow_end_clip) / ATTACK_SPEED;
	};
	// 刃が来る方向を読めるよう、振り込み前に刀身を短く光らせる.
	constexpr float TELL_CLIP{ 1.76f };
	const float tell_at{ time_at(TELL_CLIP) };
	if (previous < tell_at && tell_at <= m_ElapsedTime && m_ElapsedTime < slow_start)
	{
		auto* p_particles{ ServiceLocator::Get<ParticleSystem>() };
		const auto* p_cameras{ ServiceLocator::Get<CameraManager>() };
		const auto* p_camera{ p_cameras ? p_cameras->GetActive() : nullptr };
		CapsuleCollider::SegmentSample blade{};
		if (p_particles && p_camera &&
			GetBoss()->TrySampleBossSwordTraceSegment("boss_attack1", clip_at(m_ElapsedTime), GetBoss()->GetTransform(), 1.0f, blade))
		{
			for (const float roll : { DirectX::XM_PIDIV4, -DirectX::XM_PIDIV4 }) {
				p_particles->SpawnSlash(blade.ParryBladePoint, p_camera->GetForward(), roll,
					0.26f, 0.049f, { 1.0f, 0.72f, 0.28f, 0.88f }, 0.065f);
			}
		}
	}
	float clip_time{ clip_at(m_ElapsedTime) };
	if (m_ElapsedTime >= windup + active)
	{
		if (!m_IsRecovering) { BeginAttackClip("boss_attack2"); m_IsRecovering = true; }
		const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
		clip_time = duration * std::clamp((m_ElapsedTime - windup - active) / (std::max)(recovery, 0.001f), 0.0f, 1.0f);
	}
	GetBoss()->SetCurrentFrame(std::clamp(clip_time, 0.0f, GetBoss()->GetCurrentAnimationDurationSeconds()) * 30.0f);
	// 更新間に通過した斬撃区間をサンプルし、移動中の剣を判定へ渡す.
	const float cut_start = (std::max)(windup, time_at(2.25f));
	const float cut_end = (std::min)(windup + active, time_at(READABLE_CUT_END));
	bool trace_queued = false;
	if (cut_start <= cut_end && m_ElapsedTime >= cut_start && previous < cut_end)
	{
		const float first = (std::max)(previous, cut_start), last = (std::min)(m_ElapsedTime, cut_end);
		const float clip_first = clip_at(first);
		const float clip_last = clip_at(last);
		const std::size_t intervals = static_cast<std::size_t>(std::ceil((clip_last - clip_first) * 240.0f));
		std::array<CapsuleCollider::SegmentSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> samples{};
		bool valid = intervals < samples.size();
		for (std::size_t index = 0; valid && index <= intervals; ++index)
		{
			const float u = intervals > 0 ? static_cast<float>(index) / static_cast<float>(intervals) : 0.0f;
			const float sample_clip = clip_first + (clip_last - clip_first) * u;
			const float sample_elapsed = std::clamp(time_at(sample_clip), first, last);
			const float sample_backstep = LegacyBossRootMotion::Delta(previous, sample_elapsed, 0.0f,
				0.667f, -0.667f * 10.0f * 0.14f * SPACE, MyEasing::Type::Liner);
			const float sample_lunge = LegacyBossRootMotion::Delta(previous, sample_elapsed, lunge_start,
				LUNGE_DURATION, LUNGE_DISTANCE, MyEasing::Type::InOutSine);
			Transform owner_pose = GetBoss()->GetTransform();
			owner_pose.Position = {frame_start.Position.x + m_BackstepDirection.x * sample_backstep + m_LungeDirection.x * sample_lunge,
				frame_start.Position.y, frame_start.Position.z + m_BackstepDirection.z * sample_backstep + m_LungeDirection.z * sample_lunge};
			const float fraction = std::clamp((sample_elapsed - previous) / delta_time, 0.0f, 1.0f);
			valid = GetBoss()->TrySampleBossSwordTraceSegment("boss_attack1", sample_clip, owner_pose, fraction, samples[index]);
		}
		if (valid) { trace_queued = GetBoss()->QueueBossSwordTrace({ samples.data(), intervals + 1 }); }
	}
	GetBoss()->SetAttackColliderActive(trace_queued);

	// 同じtickで戻しまで跨いでも、剣の通過を一度判定してから遷移する.
	if (m_ElapsedTime >= windup + active + recovery && !trace_queued)
	{
		const bool target_in_range = DistanceSqToTargetXZ() <= GetBoss()->GetLoseRange() * GetBoss()->GetLoseRange();
		GetBoss()->ChangeState(target_in_range ? BossState::eID::Move : BossState::eID::Idle);
	}
}

// 再生速度と攻撃判定を戻す.
void Attack::Exit()
{
	GetBoss()->SetAnimPlaybackSpeed(1.0f);
	GetBoss()->SetAttackColliderActive(false);
}

} // namespace BossState
