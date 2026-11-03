#include "BeamAttack.h"

#include <algorithm>
#include <cmath>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/60_Combat/CombatTuning.h"

namespace BossState {

	// 初期化.
	BeamAttack::BeamAttack(Boss* pOwner) noexcept
		: BossStateBase	( pOwner )
		, m_ElapsedTime	{ 0.0f }
		, m_ClipPhase	{ 0 }
	{
	}

	// レーザー攻撃の予備動作を開始.
	void BeamAttack::Enter()
	{
		BeginAttackClip("boss_beem1");
		m_ElapsedTime = 0.0f;
		m_ClipPhase = 0;
		GetBoss()->SetAttackColliderActive(false);
		GetBoss()->SetAttackAmount(CombatTuning::Get().BeamAmount);
	}

	// 発射段階に合わせて再生とレーザーの掃引判定を更新.
	void BeamAttack::Update()
	{
		const float windup   = CombatTuning::Get().BeamWindup;
		const float active   = CombatTuning::Get().BeamActive;
		const float recovery = CombatTuning::Get().BeamRecovery;

		const float delta_time = GameTime::GetDeltaTime();
		if (!std::isfinite(delta_time) || delta_time <= 0.0f) { return; }
		const float previous = m_ElapsedTime;
		m_ElapsedTime += delta_time;
		// 発射前の向きを追尾.
		if (previous < windup && DistanceSqToTargetXZ() > 1e-8f)
		{
			Transform transform = GetBoss()->GetTransform();
			transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg());
			GetBoss()->SetTransform(transform);
		}
		// 予備動作・発射・後隙に対応するクリップへ切り替える.
		const unsigned int phase = m_ElapsedTime < windup ? 0u : (m_ElapsedTime < windup + active ? 1u : 2u);
		if (phase != m_ClipPhase)
		{
			BeginAttackClip(phase == 1 ? "boss_beem2" : "Anims_3");
			m_ClipPhase = phase;
		}
		float clip_time = std::clamp(m_ElapsedTime / (std::max)(windup, 0.001f), 0.0f, 1.0f);
		// 発射区間の終端をまたいだフレームも、通過済みの範囲は判定する.
		GetBoss()->SetLaserAttackInterval(previous - windup, m_ElapsedTime - windup, active);
		const bool attack_crossed = active > 0.0f && previous < windup + active && m_ElapsedTime > windup;
		if (phase == 1)
		{
			clip_time = (m_ElapsedTime - windup) * 0.6f / (std::max)(active, 0.001f);
		}
		else
		{
			if (phase == 2)
			{
				clip_time = GetBoss()->GetCurrentAnimationDurationSeconds() *
					std::clamp((m_ElapsedTime - windup - active) / (std::max)(recovery, 0.001f), 0.0f, 1.0f);
			}
		}
		GetBoss()->SetCurrentFrame(std::clamp(clip_time, 0.0f, GetBoss()->GetCurrentAnimationDurationSeconds()) * 30.0f);

		// Exitで掃引が消えるため、今回の衝突検出を終えてから遷移する.
		if (m_ElapsedTime >= windup + active + recovery && !attack_crossed)
		{
			const bool target_in_range = DistanceSqToTargetXZ() <= GetBoss()->GetLoseRange() * GetBoss()->GetLoseRange();
			GetBoss()->ChangeState(target_in_range ? BossState::eID::Move : BossState::eID::Idle);
		}
	}

	// 再生速度と攻撃判定を戻す.
	void BeamAttack::Exit()
	{
		GetBoss()->SetAnimPlaybackSpeed(1.0f);
		GetBoss()->SetAttackColliderActive(false);
	}

} // namespace BossState
