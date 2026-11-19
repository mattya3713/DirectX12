#include "DodgeExecute.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/30_Dodge/DodgeRootMotion.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/40_Collision/CollisionDetector.h"
#include "00_Game/40_Collision/00_Core/ColliderBase.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "10_Ggraphic/20_Render/PostProcess/PostProcessPipeline.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace PlayerState {

// 初期化.
DodgeExecute::DodgeExecute(Player* pOwner) noexcept
	: DodgeBase			( pOwner )
	, m_Tracks				{}
	, m_TraveledDistance	{ 0.0f }
	, m_IsJustDodgeJudged	{ false }
	, m_AttackInputBuffer	{}
	, m_ParryInputBuffer	{}
	, m_DodgeInputBuffer	{}
{
}

// 通常回避の準備.
void DodgeExecute::Enter()
{
	DodgeBase::Enter();
	ClearInputBuffers();

	// 開始時に通常回避の設定を確定.
	m_Tracks = ActionTimelineSettings::ReadDodge(ActionTimelineSettings::Read(ActionTimelineSettings::DODGE_FILE));
	if (!GetPlayer()->HasNamedClip(m_Tracks.Clip)) {
		m_Tracks.Clip = ActionTimelineSettings::DODGE_CLIP;
	}
	m_Distance         = m_Tracks.Distance;
	m_MaxTime          = m_Tracks.Duration;
	m_TraveledDistance = 0.0f;
	m_IsJustDodgeJudged = false;

	// 設定したクリップと切り替え時間で再生.
	GetPlayer()->SetNextAnimationBlendDuration(m_Tracks.Blend);
	ApplyNamedClip(m_Tracks.Clip.c_str());
	GetPlayer()->SetAnimationLooping(false);
	GetPlayer()->SetAnimPlaybackSpeed(m_Tracks.Speed);

	// 開始時刻の被弾判定を無敵区間に合わせる.
	GetPlayer()->SetDamageColliderActive(!ActionTimelineSettings::IsInvincible(m_Tracks, 0.0f));
}

// 先行入力と無敵を解除.
void DodgeExecute::Exit()
{
	ClearInputBuffers();
	DodgeBase::Exit();
}

// 先行入力とジャスト回避中の移動を更新.
void DodgeExecute::Update()
{
	if (m_IsJustDodgeJudged) { UpdateJustDodgeMovement(); }
	VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
	if (!p_pad)
	{
		ClearInputBuffers();
		return;
	}
	const float delta_time = GameTime::GetDeltaTime();
	m_AttackInputBuffer.Update(delta_time, p_pad->IsActionDown(VirtualPad::eGameAction::Attack));
	m_ParryInputBuffer.Update(delta_time, p_pad->IsActionDown(VirtualPad::eGameAction::Parry));
	m_DodgeInputBuffer.Update(delta_time, p_pad->IsActionDown(VirtualPad::eGameAction::Dodge));
}

// 回避移動と終了後の遷移.
void DodgeExecute::LateUpdate()
{
	// 成立後は自由移動、通常回避は設定した曲線で本体を動かす.
	if (m_IsJustDodgeJudged)
	{
		const float delta = GameTime::GetDeltaTime();
		if (!std::isfinite(delta) || delta <= 0.0f) { return; }
		m_CurrentTime = std::min(m_CurrentTime + delta, m_MaxTime);
		GetPlayer()->AddPosition(GetPlayer()->GetMoveVec());
		AimJustDodgeAtBoss();
		GetPlayer()->SetCurrentFrame(m_CurrentTime * 2.0f * 30.0f);
	}
	else
	{
		const float prev_time = m_CurrentTime;
		m_CurrentTime = std::min(m_CurrentTime + GameTime::GetDeltaTime(), m_MaxTime);

		const float prev_dist    = ActionTimelineSettings::DodgeDistanceAt(m_Tracks, prev_time);
		const float current_dist = ActionTimelineSettings::DodgeDistanceAt(m_Tracks, m_CurrentTime);
		const float move_amount  = current_dist - prev_dist;

		GetPlayer()->AddPosition({ m_InputVec.x * move_amount, 0.0f, m_InputVec.y * move_amount });

		m_TraveledDistance = current_dist;

		// 区間を跨いだ最後のtickでも、従来通りジャスト回避の判定機会を残す.
		if (prev_time < m_Tracks.InvincibleEnd && m_CurrentTime >= m_Tracks.InvincibleStart &&
			m_Tracks.InvincibleStart < m_Tracks.InvincibleEnd) {
			CheckJustDodge();
		}
		if (m_IsJustDodgeJudged) { return; }
		GetPlayer()->SetDamageColliderActive(!ActionTimelineSettings::IsInvincible(m_Tracks, m_CurrentTime));
	}

	if (m_CurrentTime >= m_MaxTime)
	{
		// 回避終了後に使う先行入力を取り出す.
		const bool queued_attack = m_AttackInputBuffer.Consume();
		const bool queued_parry = m_ParryInputBuffer.Consume();
		const bool queued_dodge = m_DodgeInputBuffer.Consume();
		VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
		Player* p_player = GetPlayer();
		const bool special = p_pad &&
			(p_pad->IsActionDown(VirtualPad::eGameAction::SpecialAttack) || p_pad->IsActionPress(VirtualPad::eGameAction::SpecialAttack)) &&
			p_player->GetCurrentUltValue() >= p_player->GetMaxUltValue();
		const bool dodge = queued_dodge || (p_pad && p_pad->IsActionDown(VirtualPad::eGameAction::Dodge));
		const bool parry = queued_parry || (p_pad && p_pad->IsActionDown(VirtualPad::eGameAction::Parry));
		const bool attack = queued_attack || (p_pad &&
			(p_pad->IsActionDown(VirtualPad::eGameAction::Attack) || p_pad->IsActionPress(VirtualPad::eGameAction::Attack)));
		const DirectX::XMFLOAT2 input_vec = p_pad ? p_pad->GetAxisInput(VirtualPad::eGameAxisAction::Move) : DirectX::XMFLOAT2{};
		const bool moving = std::isfinite(input_vec.x) && std::isfinite(input_vec.y) &&
			static_cast<double>(input_vec.x) * input_vec.x + static_cast<double>(input_vec.y) * input_vec.y > 1e-4;
		p_player->SetMoveVec({}, PlayerAccess::MovementKey{});

		// 遷移で自身が破棄されるため、入力をすべて取り出してから切り替える.
		if (special) { p_player->ChangeState(PlayerState::eID::SpecialMove); return; }
		if (dodge) { p_player->ChangeState(PlayerState::eID::DodgeExecute); return; }
		if (parry) { p_player->ChangeState(PlayerState::eID::Parry); return; }
		if (attack) { p_player->ChangeState(PlayerState::eID::AttackCombo_0); return; }
		p_player->ChangeState(moving ? PlayerState::eID::Run : PlayerState::eID::Idle);
		return;
	}
}

// 敵の攻撃とのすれ違いを判定.
void DodgeExecute::CheckJustDodge()
{
	if (m_IsJustDodgeJudged) { return; }

	CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>();
	if (!p_detector) { return; }

	// 無敵中は被弾イベントがないため、攻撃との水平距離で判定.
	const DirectX::XMFLOAT3& player_pos = GetPlayer()->GetPosition();

	for (ColliderBase* p_collider : p_detector->GetColliders())
	{
		if (!p_collider || !p_collider->IsActive()) { continue; }
		if (p_collider->GetMyMask() != eCollisionGroup::EnemyAttack) { continue; }

		const DirectX::XMFLOAT3 attack_pos = p_collider->GetPosition();
		const float dx = attack_pos.x - player_pos.x;
		const float dz = attack_pos.z - player_pos.z;
		float distance_sq = dx * dx + dz * dz;
		if (p_collider->GetShapeType() == ColliderBase::eShapeType::Capsule)
		{
			distance_sq = static_cast<const CapsuleCollider*>(p_collider)->DistanceToSweepXZSq(player_pos);
		}

		// 成立距離はCombatTuningのJustDodgeRadius(エディタで調整可能).
		const float radius = CombatTuning::Get().JustDodgeRadius;
		if (distance_sq <= radius * radius)
		{
			Boss* p_boss = ServiceLocator::Get<Boss>();
			if (!p_boss || !p_boss->TryBeginJustDodge(p_collider)) { continue; }

			m_IsJustDodgeJudged = true;
			GetPlayer()->AddUltValue(900.0f * GetPlayer()->ComboMultiplier(), PlayerAccess::ComboEconomyKey{});
			GetPlayer()->StartJustDodgeAfterimages();
			GetPlayer()->StartJustDodgeCounterEffect(p_boss);
			if (PostProcessPipeline* p_post_process = ServiceLocator::Get<PostProcessPipeline>()) {
				p_post_process->StartJustDodgeCircle();
			}
			EnterJustDodge();

			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogInfo("Just Dodge!");
			}
			return;
		}
	}
}

// ジャスト回避を開始.
void DodgeExecute::EnterJustDodge()
{
	GetPlayer()->SetDamageColliderActive(false);
	m_CurrentTime = 0.0f;
	m_MaxTime = 2.5f / 2.0f;
	ClearInputBuffers();
	GetPlayer()->SetMoveVec({}, PlayerAccess::MovementKey{});
	ApplyNamedClip("player_perfect_dodge");
	if (!std::isfinite(GetPlayer()->GetCurrentAnimationDurationSeconds()) ||
		GetPlayer()->GetCurrentAnimationDurationSeconds() < 2.5f)
	{
		throw std::runtime_error("Just dodge native clip is unavailable.");
	}
	GetPlayer()->SetAnimationLooping(false);
	GetPlayer()->SetAnimPlaybackSpeed(2.0f);
	GetPlayer()->SetCurrentFrame(0.0f);
	AimJustDodgeAtBoss();
}

// カメラ基準でジャスト回避中の移動量を算出.
void DodgeExecute::UpdateJustDodgeMovement()
{
	Player* p_player = GetPlayer();
	p_player->SetMoveVec({}, PlayerAccess::MovementKey{});
	VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
	CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
	CameraBase* p_camera = p_cameras ? p_cameras->GetActive() : nullptr;
	if (!p_pad || !p_camera) { return; }
	const DirectX::XMFLOAT2 input = p_pad->GetAxisInput(VirtualPad::eGameAxisAction::Move);
	if (!std::isfinite(input.x) || !std::isfinite(input.y)) { return; }
	// シェイクを含まないカメラ基準を水平面へ合わせる.
	DirectX::XMFLOAT3 forward{}, right{};
	p_camera->GetMovementBasis(forward, right);
	const float forward_length = std::hypot(forward.x, forward.z);
	const float right_length = std::hypot(right.x, right.z);
	if (!std::isfinite(forward_length) || !std::isfinite(right_length) ||
		forward_length <= 1e-6f || right_length <= 1e-6f) { return; }
	DirectX::XMFLOAT3 movement{
		forward.x / forward_length * input.y + right.x / right_length * input.x, 0.0f,
		forward.z / forward_length * input.y + right.z / right_length * input.x};
	const float length = std::hypot(movement.x, movement.z);
	if (!std::isfinite(length)) { return; }
	// 斜め入力を制限し、残り時間だけ半速で移動.
	if (length > 1.0f) { movement.x /= length; movement.z /= length; }
	const float delta = GameTime::GetDeltaTime();
	const float speed = p_player->GetRunMoveSpeed();
	if (!std::isfinite(delta) || delta <= 0.0f || !std::isfinite(speed) || speed < 0.0f) { return; }
	const float active_delta = std::min(delta, std::max(0.0f, m_MaxTime - m_CurrentTime));
	movement.x *= speed * 0.5f * active_delta;
	movement.z *= speed * 0.5f * active_delta;
	p_player->SetMoveVec(movement, PlayerAccess::MovementKey{});
}

// ボスへ正対.
void DodgeExecute::AimJustDodgeAtBoss()
{
	Player* p_player = GetPlayer();
	if (const Boss* cp_boss = ServiceLocator::Get<Boss>())
	{
		const DirectX::XMFLOAT3 target = cp_boss->GetPosition();
		const DirectX::XMFLOAT3 position = p_player->GetPosition();
		const float dx = target.x - position.x, dz = target.z - position.z;
		if (std::isfinite(dx) && std::isfinite(dz) && (dx != 0.0f || dz != 0.0f))
		{
			Transform transform = p_player->GetTransform();
			transform.Rotation.y = std::atan2f(dx, dz);
			p_player->SetTransform(transform);
		}
	}
}

// 三種の先行入力バッファを消去.
void DodgeExecute::ClearInputBuffers() noexcept
{
	m_AttackInputBuffer.Clear();
	m_ParryInputBuffer.Clear();
	m_DodgeInputBuffer.Clear();
}

} // namespace PlayerState
