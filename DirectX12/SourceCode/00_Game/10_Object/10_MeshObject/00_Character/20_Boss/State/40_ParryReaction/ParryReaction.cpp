#include "ParryReaction.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "99_Utility/DirectXMath/DirectXMathExpansion.h"
#include "99_Utility/Math/Easing/Easing.h"

namespace {
	constexpr float PARRY_REACTION_ROTATE_SPEED = 720.0f; // 度/秒.
	constexpr float ANIMATION_FRAMES_PER_SECOND = 30.0f; // アニメーションのフレームレート.
	constexpr float PARRY_FREEZE_SECONDS = 0.3f; // 接触姿勢を止める実時間(秒).

	// 硬直中ヒットの吹き飛び残速の減衰率(1/秒).
	constexpr float STAGGER_KNOCK_BACK_DAMPING = 8.0f;
}

namespace BossState {

// 初期化.
ParryReaction::ParryReaction(Boss* pOwner, const DirectX::XMFLOAT3& TargetPosition, float TargetYawDeg, float Duration,
	bool DelayedReaction, const char* pPauseClip, float PauseSeconds) noexcept
	: BossStateBase			( pOwner )
	, m_StartPosition		{}
	, m_TargetPosition		{ TargetPosition }
	, m_TargetYawDeg			{ TargetYawDeg }
	, m_Duration			{ Duration }
	, m_ElapsedTime			{ 0.0f }
	, m_IsDelayedReaction	{ DelayedReaction }
	, m_pPauseClip			{ pPauseClip }
	, m_PauseSeconds		{ PauseSeconds }
	, m_Phase				{ Phase::Freeze }
	, m_PhaseElapsed		{ 0.0f }
	, m_AnimationDuration	{ 0.0f }
	, m_AnimationSpeed		{ 1.0f }
	, m_KnockBackVelocity	{ 0.0f, 0.0f, 0.0f }
{
}

// 接触姿勢で静止する準備.
void ParryReaction::Enter()
{
	m_ElapsedTime   = 0.0f;
	m_StartPosition = GetBoss()->GetPosition();
	m_Phase = Phase::Freeze;
	m_PhaseElapsed = 0.0f;
	// 接触時のフレームで止める.
	if (m_pPauseClip) { BeginAttackClip(m_pPauseClip); }
	else { m_PauseSeconds = GetBoss()->GetCurrentAnimationSeconds(); }
	const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
	if (!std::isfinite(duration) || duration <= 0.0f || !std::isfinite(m_PauseSeconds)) {
		throw std::runtime_error("Parry contact clip unavailable.");
	}
	GetBoss()->SetAnimationLooping(false);
	GetBoss()->SetAnimPlaybackSpeed(0.0f);
	GetBoss()->SetCurrentFrame(std::clamp(m_PauseSeconds, 0.0f, duration) * ANIMATION_FRAMES_PER_SECOND);

	// 前状態のExitで確定した高さを維持する.
	m_TargetPosition.y = m_StartPosition.y;

	GetBoss()->SetAttackColliderActive(false); // パリィされた硬直中は攻撃判定を出さない.
}

// 位置合わせとリアクションの更新.
void ParryReaction::Update()
{
	// 硬直中は他の処理が有効化しても攻撃判定を止める.
	GetBoss()->SetAttackColliderActive(false);

	// 位置合わせはゲーム時間、モーションは実時間で進める.
	const float delta_time = GameTime::GetDeltaTime();
	const float animation_delta = GameTime::GetUnscaledDeltaTime();
	if (!std::isfinite(delta_time) || delta_time < 0.0f || !std::isfinite(animation_delta) || animation_delta < 0.0f) { return; }
	m_ElapsedTime += delta_time;
	UpdateAnimation(animation_delta);

	// 硬直中に受けた吹き飛び要求を消費.
	const DirectX::XMFLOAT3 knock_back = GetBoss()->ConsumePendingStaggerKnockBack();
	m_KnockBackVelocity.x += knock_back.x;
	m_KnockBackVelocity.z += knock_back.z;

	// 目標位置と向きへ補間.
	GetBoss()->RotateToTarget(m_TargetYawDeg, PARRY_REACTION_ROTATE_SPEED);

	const float clamped_time = std::min(m_ElapsedTime, m_Duration);
	DirectX::XMFLOAT3 position = {};
	MyEasing::UpdateEasing(MyEasing::Type::OutCubic, clamped_time, m_Duration, m_StartPosition, m_TargetPosition, position);

	// 絶対位置を設定するため、吹き飛び残速を毎フレーム上乗せ.
	position.x += m_KnockBackVelocity.x * delta_time;
	position.z += m_KnockBackVelocity.z * delta_time;
	GetBoss()->SetPosition(position);

	// フレームレートに依存しない減衰.
	const float damp = std::exp(-STAGGER_KNOCK_BACK_DAMPING * delta_time);
	m_KnockBackVelocity.x *= damp;
	m_KnockBackVelocity.z *= damp;

	if (m_Phase == Phase::Finished && m_ElapsedTime >= m_Duration)
	{
		GetBoss()->ChangeState(BossState::eID::Idle);
	}
}

// 攻撃判定を止め、再生速度を戻す.
void ParryReaction::Exit()
{
	GetBoss()->SetAttackColliderActive(false);
	GetBoss()->SetAnimPlaybackSpeed(1.0f);
}

// 静止・被弾・復帰の再生を進める.
void ParryReaction::UpdateAnimation(float Delta)
{
	float remaining = Delta;
	// 旧Boss個別時計の.03秒(.1倍)は、実時間では.3秒の静止.
	for (unsigned int transition = 0; transition < 4 && m_Phase != Phase::Finished; ++transition)
	{
		const float duration = m_Phase == Phase::Freeze ? PARRY_FREEZE_SECONDS : m_AnimationDuration / m_AnimationSpeed;
		const float step = (std::min)(remaining, (std::max)(0.0f, duration - m_PhaseElapsed));
		m_PhaseElapsed += step;
		remaining -= step;
		if (m_Phase != Phase::Freeze) {
			GetBoss()->SetCurrentFrame((std::min)(m_PhaseElapsed * m_AnimationSpeed, m_AnimationDuration) * ANIMATION_FRAMES_PER_SECOND);
		}
		if (m_PhaseElapsed < duration) { break; }
		m_PhaseElapsed = 0.0f;
		switch (m_Phase)
		{
		case Phase::Freeze:
			m_Phase = Phase::Impact;
			SelectAnimation(m_IsDelayedReaction ? "boss_down1" : "boss_take_damage", m_IsDelayedReaction ? 2.0f : 1.0f);
			break;
		case Phase::Impact:
			if (m_IsDelayedReaction) {
				m_Phase = Phase::Stagger;
				SelectAnimation("boss_down2", 4.0f);
			}
			else { m_Phase = Phase::Finished; }
			break;
		case Phase::Stagger:
			m_Phase = Phase::Recover;
			SelectAnimation("boss_down3", 3.0f);
			break;
		case Phase::Recover:
			m_Phase = Phase::Finished;
			break;
		default: break;
		}
		if (remaining <= 0.0f) { break; }
	}
}

// リアクションのモーションを選択.
void ParryReaction::SelectAnimation(const char* pClipName, float Speed)
{
	BeginAttackClip(pClipName);
	m_AnimationDuration = GetBoss()->GetCurrentAnimationDurationSeconds();
	if (!std::isfinite(m_AnimationDuration) || m_AnimationDuration <= 0.0f) {
		throw std::runtime_error("Parry reaction clip unavailable.");
	}
	m_AnimationSpeed = Speed;
}

} // namespace BossState
