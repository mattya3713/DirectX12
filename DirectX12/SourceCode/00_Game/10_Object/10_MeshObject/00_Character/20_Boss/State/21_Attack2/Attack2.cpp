#include "Attack2.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/60_Combat/CombatTuning.h"

namespace {
	constexpr float ATTACK_ROTATE_SPEED = 360.0f; // 攻撃中の振り向き速度(度/秒).
}

namespace BossState {

// 初期化.
Attack2::Attack2(Boss* pOwner) noexcept
	: BossStateBase	( pOwner )
	, m_ElapsedTime	{ 0.0f }
{
}

// 互換用の攻撃を開始.
void Attack2::Enter()
{
	BeginAttackClip("boss_attack2");
	m_ElapsedTime = 0.0f;
	GetBoss()->SetAttackColliderActive(false);
	GetBoss()->SetAttackAmount(CombatTuning::Get().Boss2Amount);
}

// 攻撃の再生と剣の通過判定を更新.
void Attack2::Update()
{
	// 編集中の変更を反映するため、判定窓を毎フレーム読む.
	const float windup   = CombatTuning::Get().Boss2Windup;
	const float active   = CombatTuning::Get().Boss2Active;
	const float recovery = CombatTuning::Get().Boss2Recovery;

	const float delta_time = GameTime::GetDeltaTime();
	if (!std::isfinite(delta_time) || delta_time <= 0.0f) { return; }
	const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
	if (!std::isfinite(windup) || !std::isfinite(active) || !std::isfinite(recovery) ||
		windup <= 0.0f || active <= 0.0f || recovery <= 0.0f || !std::isfinite(duration) || duration <= 0.0f) {
		GetBoss()->SetAttackColliderActive(false);
		throw std::runtime_error("Invalid Attack2 timing");
	}
	const float previous = m_ElapsedTime;
	const Transform frame_start = GetBoss()->GetTransform();
	GetBoss()->ClearAttackTrace();
	m_ElapsedTime += delta_time;
	if (!std::isfinite(m_ElapsedTime)) { throw std::runtime_error("Attack2 clock overflow"); }
	DriveAttackAnimation(m_ElapsedTime, windup, active, recovery, 1.35f, 2.78f);

	GetBoss()->RotateToTarget(AngleToTargetDeg(), ATTACK_ROTATE_SPEED);

	// 更新間の有効区間をサンプルし、旋回中の剣の軌跡を判定へ渡す.
	bool trace_queued = false;
	const float end = windup + active;
	if (m_ElapsedTime >= windup && previous < end)
	{
		const float first = (std::max)(previous, windup);
		const float last = (std::min)(m_ElapsedTime, std::nextafter(end, windup));
		const float cue_start = std::clamp(1.35f, 0.0f, duration);
		const float cue_end = std::clamp(2.78f, cue_start, duration);
		const float clip_first = cue_start + (cue_end - cue_start) * ((first - windup) / active);
		const float clip_last = cue_start + (cue_end - cue_start) * ((last - windup) / active);
		std::array<CapsuleCollider::SegmentSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> samples{};
		const std::size_t intervals = static_cast<std::size_t>((std::min)(
			static_cast<float>(samples.size() - 1), std::ceil((clip_last - clip_first) * 240.0f)));
		const float yaw_delta = std::remainder(GetBoss()->GetTransform().Rotation.y - frame_start.Rotation.y, DirectX::XM_2PI);
		bool valid = true;
		for (std::size_t index = 0; valid && index <= intervals; ++index)
		{
			const float u = intervals > 0 ? static_cast<float>(index) / static_cast<float>(intervals) : 0.0f;
			const float elapsed = first + (last - first) * u;
			const float fraction = std::clamp((elapsed - previous) / delta_time, 0.0f, 1.0f);
			Transform owner_pose = frame_start;
			owner_pose.Rotation.y += yaw_delta * fraction;
			valid = GetBoss()->TrySampleBossSwordTraceSegment("boss_attack2", clip_first + (clip_last - clip_first) * u,
				owner_pose, fraction, samples[index]);
		}
		if (valid) { trace_queued = GetBoss()->QueueBossSwordTrace({samples.data(), intervals + 1}); }
	}
	GetBoss()->SetAttackColliderActive(trace_queued);

	// 自然終了で当更新の剣の通過まで消さない.
	if (m_ElapsedTime >= windup + active + recovery && !trace_queued)
	{
		const bool target_in_range = DistanceSqToTargetXZ() <= GetBoss()->GetLoseRange() * GetBoss()->GetLoseRange();
		GetBoss()->ChangeState(target_in_range ? BossState::eID::Move : BossState::eID::Idle);
	}
}

// 再生速度と攻撃判定を戻す.
void Attack2::Exit()
{
	GetBoss()->SetAnimPlaybackSpeed(1.0f);
	GetBoss()->SetAttackColliderActive(false);
}

} // namespace BossState
