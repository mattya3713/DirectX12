#include "JumpOnly.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_GameLoop/Time/Time.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace BossState {
	JumpOnly::JumpOnly(Boss* pOwner) noexcept : BossStateBase{pOwner} {}

	void JumpOnly::FaceTarget()
	{
		if (DistanceSqToTargetXZ() <= 1e-8f) { return; }
		Transform transform = GetBoss()->GetTransform();
		transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg());
		GetBoss()->SetTransform(transform);
	}
	void JumpOnly::SelectClip(const char* Name)
	{
		BeginAttackClip(Name);
		const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
		if (!std::isfinite(duration) || duration <= 0.0f) { throw std::runtime_error("JumpOnly clip is unavailable."); }
	}
	void JumpOnly::Enter()
	{
		m_Elapsed = 0.0f;
		m_Floor = GetBoss()->GetPosition().y;
		m_LandingCaptured = false;
		m_Phase = LegacyBossJumpOnly::Phase::Windup;
		GetBoss()->SetAttackColliderActive(false);
		GetBoss()->SetJumpOnlyPresentation(true, {});
		FaceTarget();
		SelectClip("boss_jump_attack1");
	}
	void JumpOnly::Update()
	{
		const float delta = GameTime::GetDeltaTime();
		if (!std::isfinite(delta) || delta <= 0.0f) { return; }
		const float previous = m_Elapsed;
		m_Elapsed += delta;
		if (!std::isfinite(m_Elapsed)) { throw std::runtime_error("JumpOnly clock overflow."); }
		const auto frame = LegacyBossJumpOnly::Sample(m_Elapsed);
		const bool attack = LegacyBossJumpOnly::CrossesLanding(previous, m_Elapsed);
		const auto phase = attack ? LegacyBossJumpOnly::Phase::Fall : frame.Stage;
		const bool relocating = !m_LandingCaptured && m_Elapsed >= LegacyBossJumpOnly::FallStart;
		Transform before_relocation = GetBoss()->GetTransform();
		if (relocating)
		{
			m_Landing = LegacyBossJumpOnly::Landing(GetBoss()->GetPosition(), GetBoss()->GetTargetPos(), m_Floor);
			m_LandingCaptured = true;
		}
		Transform transform = GetBoss()->GetTransform();
		if (m_LandingCaptured && (frame.Stage == LegacyBossJumpOnly::Phase::Fall || m_Phase != LegacyBossJumpOnly::Phase::Recovery)) { transform.Position = m_Landing; }
		transform.Position.y = m_Floor + frame.Height;
		GetBoss()->SetTransform(transform);
		if (previous < LegacyBossJumpOnly::FallStart) { FaceTarget(); }
		if (relocating)
		{
			before_relocation.Position.y = m_Floor + 6.0f*LegacyBossJumpOnly::Space;
			Transform after_relocation = GetBoss()->GetTransform();
			after_relocation.Position.y = m_Floor + 12.0f*LegacyBossJumpOnly::Space;
			GetBoss()->SetJumpOnlyMotionBreak(before_relocation,after_relocation,
				std::clamp((LegacyBossJumpOnly::FallStart-previous)/delta,0.0f,1.0f));
		}
		if (phase != m_Phase)
		{
			if (phase == LegacyBossJumpOnly::Phase::Fall)
			{
				SelectClip("boss_jump_attack2");
				// 消えていた間の姿勢を、再出現後へ混ぜない.
				GetBoss()->ClearAnimationCrossFade();
			}
			else if (phase == LegacyBossJumpOnly::Phase::Recovery) { SelectClip("Anims_3"); }
			m_Phase = phase;
		}
		DirectX::XMFLOAT4 warning{};
		if (frame.Warning || attack)
		{
			const auto landing = m_LandingCaptured ? m_Landing : LegacyBossJumpOnly::Landing(GetBoss()->GetPosition(), GetBoss()->GetTargetPos(), m_Floor);
			warning = {landing.x, landing.y, landing.z, LegacyBossJumpOnly::Radius};
		}
		GetBoss()->SetJumpOnlyPresentation(frame.Visible, warning);
		const float impact_fraction = attack ? std::clamp((LegacyBossJumpOnly::FallEnd-previous)/delta, 0.0f, 1.0f) : 1.0f;
		GetBoss()->SetJumpOnlyColliderActive(attack, impact_fraction);
		const float local = m_LandingCaptured ? frame.LocalTime : m_Elapsed;
		const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
		const float clip_time = phase == LegacyBossJumpOnly::Phase::Fall ?
			std::clamp((m_Elapsed-LegacyBossJumpOnly::FallStart)/(LegacyBossJumpOnly::FallEnd-LegacyBossJumpOnly::FallStart), 0.0f, 1.0f)*LegacyBossJumpOnly::LandingClipTime : local*3.0f;
		GetBoss()->SetCurrentFrame(std::clamp(clip_time, 0.0f, duration)*30.0f);
		// 着地の姿勢と一撃を、衝突処理が終わるまで残す.
		if (frame.Stage == LegacyBossJumpOnly::Phase::Recovery && frame.LocalTime >= duration/3.0f && !attack)
		{
			const bool target_in_range = DistanceSqToTargetXZ() <= GetBoss()->GetLoseRange()*GetBoss()->GetLoseRange();
			GetBoss()->ChangeState(target_in_range ? BossState::eID::Move : BossState::eID::Idle);
			return;
		}
	}
	void JumpOnly::Exit()
	{
		GetBoss()->SetAttackColliderActive(false);
		GetBoss()->SetJumpOnlyPresentation(true, {});
		Transform transform = GetBoss()->GetTransform();
		transform.Position.y = m_Floor;
		GetBoss()->SetTransform(transform);
		GetBoss()->SetAnimPlaybackSpeed(1.0f);
	}
}
