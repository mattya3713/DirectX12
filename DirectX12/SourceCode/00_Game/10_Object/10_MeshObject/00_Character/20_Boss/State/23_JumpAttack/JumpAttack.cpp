#include "JumpAttack.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossStomp.h"
#include "00_Game/60_Combat/CombatTuning.h"

namespace BossState {

	// 初期化.
	JumpAttack::JumpAttack(Boss* pOwner) noexcept
		: BossStateBase		( pOwner )
		, m_ElapsedTime		{ 0.0f }
		, m_StartHeight		{ 0.0f }
		, m_PrevHeight		{ 0.0f }
		, m_AirClipSeconds	{ 0.0f }
		, m_LeapOffset		{}
		, m_ClipPhase		{ 0 }
		, m_IsTargetCaptured	{ false }
	{
	}

	// 踏みつけの準備.
	void JumpAttack::Enter()
	{
		BeginAttackClip("boss_jump_attack1");
		m_ElapsedTime = 0.0f;
		m_PrevHeight  = 0.0f;
		m_AirClipSeconds = 0.0f;
		m_StartHeight = GetBoss()->GetPosition().y;
		m_LeapOffset = {};
		m_ClipPhase = 0;
		m_IsTargetCaptured = false;
		GetBoss()->SetAttackColliderActive(false);
		GetBoss()->SetAttackAmount(CombatTuning::Get().JumpAmount);
	}

	// 跳躍と着地判定の更新.
	void JumpAttack::Update()
	{
		const float windup        = CombatTuning::Get().JumpCrouch;
		const float air_time      = (std::max)(CombatTuning::Get().JumpAirTime, 0.001f);
		const float max_height    = CombatTuning::Get().JumpHeight;
		const float recovery      = CombatTuning::Get().JumpRecovery;

		// 時間刻みと設定値を検証.
		const float delta_time = GameTime::GetDeltaTime();
		if (!std::isfinite(delta_time) || delta_time <= 0.0f) { return; }
		if (!std::isfinite(windup) || !std::isfinite(air_time) || !std::isfinite(max_height) ||
			!std::isfinite(recovery) || windup < 0.0f || max_height < 0.0f || recovery < 0.0f) {
			GetBoss()->SetAttackColliderActive(false);
			throw std::runtime_error("Invalid Stomp timing");
		}
		// 更新前の位置と高さを判定補間用に保存.
		const float previous = m_ElapsedTime;
		const float previous_height = m_PrevHeight;
		const Transform frame_start = GetBoss()->GetTransform();
		GetBoss()->ClearAttackTrace();
		m_ElapsedTime += delta_time;
		if (!std::isfinite(m_ElapsedTime)) { throw std::runtime_error("Stomp clock overflow"); }
		// 予備動作中は相手を追い、離陸時に踏みつけ先を固定.
		if (m_ElapsedTime < windup && DistanceSqToTargetXZ() > 1e-8f)
		{
			Transform transform = GetBoss()->GetTransform();
			transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg());
			GetBoss()->SetTransform(transform);
		}
		if (!m_IsTargetCaptured && m_ElapsedTime >= windup)
		{
			if (DistanceSqToTargetXZ() > 1e-8f) {
				Transform transform = GetBoss()->GetTransform();
				transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg());
				GetBoss()->SetTransform(transform);
			}
			const auto& position = GetBoss()->GetPosition();
			const auto& target = GetBoss()->GetTargetPos();
			m_LeapOffset = { target.x - position.x, 0.0f, target.z - position.z };
			BeginAttackClip("boss_jump_attack2");
			m_AirClipSeconds = GetBoss()->GetCurrentAnimationDurationSeconds();
			if (!std::isfinite(m_AirClipSeconds) || m_AirClipSeconds <= 0.0f) { throw std::runtime_error("Stomp air clip unavailable"); }
			m_ClipPhase = 1;
			m_IsTargetCaptured = true;
		}
		// 跳躍の移動量と高さを反映.
		const float travel = m_IsTargetCaptured ? LegacyBossStomp::TravelDelta(previous, m_ElapsedTime, windup, air_time, m_AirClipSeconds) : 0.0f;
		const float height = m_IsTargetCaptured ? LegacyBossStomp::Vertical(m_ElapsedTime, windup, air_time, m_AirClipSeconds, max_height) : 0.0f;
		GetBoss()->AddPosition({ m_LeapOffset.x * travel, height - m_PrevHeight, m_LeapOffset.z * travel });
		m_PrevHeight = height;

		// 予備動作・空中・着地の区間に再生位置を合わせる.
		const float air_end = windup + LegacyBossStomp::AirDuration(air_time, m_AirClipSeconds);
		const unsigned int phase = m_ElapsedTime < windup ? 0u : (m_ElapsedTime < air_end ? 1u : 2u);
		if (phase != m_ClipPhase)
		{
			BeginAttackClip("boss_jump_attack3");
			m_ClipPhase = phase;
		}
		const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
		float clip_time = LegacyBossStomp::WindupClipTime(m_ElapsedTime, windup, duration);
		if (phase == 1) { clip_time = (m_ElapsedTime - windup) * LegacyBossStomp::AirClipSpeed; }
		else if (phase == 2) { clip_time = duration * std::clamp((m_ElapsedTime - air_end) / (std::max)(recovery, 0.001f), 0.0f, 1.0f); }
		GetBoss()->SetCurrentFrame(std::clamp(clip_time, 0.0f, duration) * 30.0f);

		// 着地を跨ぐフレームでも、接地時の判定を残す.
		std::array<LegacyBossStomp::TimeSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> times{};
		std::array<CapsuleCollider::SegmentSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> samples{};
		std::size_t count = 0;
		bool trace_queued = false;
		if (m_IsTargetCaptured && LegacyBossStomp::BuildTimeSamples(previous, m_ElapsedTime, windup, air_time, m_AirClipSeconds,
			0.0f, 0.0f, times, count) && count > 0)
		{
			for (std::size_t index = 0; index < count; ++index)
			{
				const auto& time = times[index];
				const float sample_travel = LegacyBossStomp::TravelDelta(previous, time.Elapsed, windup, air_time, m_AirClipSeconds);
				DirectX::XMFLOAT3 position = frame_start.Position;
				position.x += m_LeapOffset.x * sample_travel;
				position.y += LegacyBossStomp::Vertical(time.Elapsed, windup, air_time, m_AirClipSeconds, max_height) - previous_height;
				position.z += m_LeapOffset.z * sample_travel;
				samples[index] = LegacyBossStomp::Segment(position, GetBoss()->GetTransform().Rotation.y, time.FrameFraction);
			}
			trace_queued = GetBoss()->QueueBossLandingTrace({samples.data(), count});
		}
		GetBoss()->SetAttackColliderActive(trace_queued);

		// 着地判定を処理してから通常行動へ戻る.
		const float total_time = air_end + recovery;
		if (m_IsTargetCaptured && m_ElapsedTime >= total_time && !trace_queued)
		{
			const bool target_in_range = DistanceSqToTargetXZ() <= GetBoss()->GetLoseRange() * GetBoss()->GetLoseRange();
			GetBoss()->ChangeState(target_in_range ? BossState::eID::Move : BossState::eID::Idle);
		}
	}

	// 高さと攻撃判定を戻す.
	void JumpAttack::Exit()
	{
		GetBoss()->SetAnimPlaybackSpeed(1.0f);
		Transform transform = GetBoss()->GetTransform();
		transform.Position.y = m_StartHeight;
		GetBoss()->SetTransform(transform);

		GetBoss()->SetAttackColliderActive(false);
	}

} // namespace BossState
