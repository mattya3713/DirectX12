#include "Throwing.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"

namespace BossState {

// 初期化.
Throwing::Throwing(Boss* pOwner) noexcept
	: BossStateBase	{ pOwner }
	, m_Phase		{ Phase::Charge }
	, m_Elapsed		{ 0.0f }
	, m_IsLaunched	{ false }
{
}

// ターゲットへ向き、投擲の予備動作を開始.
void Throwing::Enter()
{
	GetBoss()->SetAttackColliderActive(false);
	Transform transform = GetBoss()->GetTransform();
	if (DistanceSqToTargetXZ() > 0.0001f) { transform.Rotation.y = DirectX::XMConvertToRadians(AngleToTargetDeg()); }
	GetBoss()->SetTransform(transform);
	m_Phase = Phase::Charge;
	m_IsLaunched = false;
	SelectClip("boss_beem1");
}

// 発射と投擲アニメーションの進行段階を更新.
void Throwing::Update()
{
	const float delta = GameTime::GetDeltaTime();
	if (!std::isfinite(delta) || delta <= 0.0f) { return; }
	// 発射できなければ段階を進めず、次の更新で再試行.
	if (m_Phase == Phase::Throw && !m_IsLaunched) {
		if (!GetBoss()->LaunchSnowball()) { return; }
		m_IsLaunched = true;
	}
	m_Elapsed += delta;
	const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
	GetBoss()->SetCurrentFrame((std::min)(m_Elapsed * 2.0f, duration) * 30.0f);
	if (m_Elapsed < duration / 2.0f) { return; }
	// クリップが終わったら予備動作・投擲・後隙を順に進める.
	switch (m_Phase) {
	case Phase::Charge:
		m_Phase = Phase::Throw;
		SelectClip("boss_beem2");
		break;
	case Phase::Throw:
		m_Phase = Phase::Recovery;
		SelectClip("Anims_3");
		break;
	case Phase::Recovery:
		GetBoss()->ChangeState(BossState::eID::Idle);
		return;
	case Phase::_MAX:
		break;
	}
}

// 攻撃判定と再生速度を戻す.
void Throwing::Exit()
{
	GetBoss()->SetAttackColliderActive(false);
	GetBoss()->SetAnimPlaybackSpeed(1.0f);
}

// 攻撃クリップを切り替え、段階の経過時間を戻す.
void Throwing::SelectClip(const char* Name)
{
	BeginAttackClip(Name);
	m_Elapsed = 0.0f;
	const float duration = GetBoss()->GetCurrentAnimationDurationSeconds();
	if (!std::isfinite(duration) || duration <= 0.0f) { throw std::runtime_error("Throwing clip unavailable"); }
}

} // namespace BossState
