#include "Player.h"

#include <array>

#include "00_Game/40_Collision/00_Core/CollisionMath.h"
#include "00_Game/60_Combat/CombatCoordinator.h"
#include "00_Game/60_Combat/SwordParryImpact.h"
#include "00_Game/60_Combat/SwordParrySweep.h"

#include <cmath>
#if _DEBUG
#include <cstdio>
#endif
#include <random>

#include <Windows.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/00_Idle/Idle.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/10_Run/Run.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/00_AttackCombo_0/AttackCombo_0.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/10_AttackCombo_1/AttackCombo_1.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/20_AttackCombo_2/AttackCombo_2.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/30_Parry/Parry.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/30_Dodge/00_DodgeExecute/DodgeExecute.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/30_Dodge/DodgeRootMotion.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/40_KnockBack/KnockBack.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/50_SpecialMove/SpecialMove.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/40_Collision/CollisionDetector.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "10_Ggraphic/20_Render/Particle/ParticleSystem.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "99_Utility/Debug/Imgui/SoundEventEditor.h"
#include "99_Utility/ObjectPool/ObjectPool.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	// 実行中のステートは呼び出しが終わってからプールへ返る.
	ObjectPool<PlayerState::Idle>& GetIdleStatePool()
	{
		static ObjectPool<PlayerState::Idle> pool;
		return pool;
	}

	ObjectPool<PlayerState::Run>& GetRunStatePool()
	{
		static ObjectPool<PlayerState::Run> pool;
		return pool;
	}
}

namespace {
	const std::string PARRY_HAND{ "player_Hand_R" };
	const std::string PARRY_SPINE{ "player_Spine" };
	constexpr DirectX::XMFLOAT3 PARRY_BLADE_POINT{ 0.175938f, -0.004521f, -0.383744f }; // 試作で測った右刀の表面.
	constexpr float KNOCKBACK_HORIZONTAL_SPEED_PER_SCALE = 40.0f / 3.0f; // 旧版の水平初速をモデル倍率1に換算.
	constexpr float KNOCKBACK_VERTICAL_SPEED_PER_SCALE   = 6.0f / 3.0f;  // 旧版の上向き初速をモデル倍率1に換算.

	// コンボフロー用の仮値(バランスは後で調整する).
	constexpr float SHAKE_BASE_INTENSITY = 0.05f; // 揺れ幅の基本値.
	constexpr float SHAKE_PER_COMBO      = 0.004f; // コンボ数1あたりの揺れ幅増加.
	constexpr float SHAKE_MAX_INTENSITY  = 0.15f;  // 揺れ幅の上限(過剰防止).

	constexpr float DODGE_YAW_BLEND_SEC = DodgeRootMotion::EntryBlendDuration;

	// 足元補正の比較フラグを環境変数から取得.
	bool ReadClearanceCompare(const char* Name, const char* Warning, bool Default)
	{
		char value[4]{};
		const DWORD length = GetEnvironmentVariableA(Name, value, 4);
		if (length == 0) { return Default; }
		if (length == 1 && value[0] == '1') { return true; }
		if (length != 0 && !(length == 1 && value[0] == '0')) { OutputDebugStringA(Warning); }
		return false;
	}
}

#if _DEBUG
// 戦闘ステートの取得.
const PlayerState::Combat* Player::GetDebugCombatState() const noexcept
{
	return dynamic_cast<const PlayerState::Combat*>(m_StateMachine.GetDebugCurrentState());
}

// 再生中のアニメーション名の取得.
const std::string* Player::GetDebugAnimationClip() const noexcept
{
	const MmdlActor* p_actor = GetMmdlActor();
	if (!p_actor) { return nullptr; }
	const int index = p_actor->GetCurrentClipIndex();
	const auto& clips = p_actor->GetClips();
	return index >= 0 && static_cast<std::size_t>(index) < clips.size() ? &clips[static_cast<std::size_t>(index)].Name : nullptr;
}
#endif

// 初期化.
Player::Player()
	: m_StateMachine                  { this }
	, m_ParryCollider                 { &GetTransform() }
	, m_PreviousParryBlade            {}
	, m_PreviousParryClip             { 0.0f }
	, m_SwordParryEnd                 { -1.0f }
	, m_SwordParryContactSeconds      { -1.0f }
	, m_SwordParryPoint               {}
	, m_SwordParryLeanAxis            {}
	, m_SwordParryReleaseElapsed      { 0.0f }
	, m_HasPreviousParryBlade         { false }
	, m_MoveVec                       { 0.0f, 0.0f, 0.0f }
	, m_KnockBackVelocity             { 0.0f, 0.0f, 0.0f }
	, m_RunMoveSpeed                  { 8.0f }
#if _DEBUG
	, m_IsRunAutoAnimSpeed            { true }
	, m_RunManualAnimSpeed            { 1.0f }
	, m_DebugRunAnimSpeed             { 1.0f }
#endif
	, m_CurrentStateID                { PlayerState::eID::None }
	, m_pJustDodgeCounterTarget       { nullptr }
	, m_JustDodgeCounterElapsed       { 0.0f }
	, m_IsJustDodgeCounterPending     { false }
	, m_LastParriedAttack             {}
	, m_LastParriedAttackEndId        { 0 }
	, m_ProcessedHitAttackIds         {}
	, m_ModelFrontOffsetDeg           { 180.0f }
	, m_IsDodgeYawCompare             { true }
	, m_DodgeYawOffsetRad             { 0.0f }
	, m_DodgeYawSeedRad               { 0.0f }
	, m_DodgeYawElapsedSec            { 0.0f }
	, m_IsCombatFootClearanceCompare  { true }
	, m_IsRunAttackFootClearance      { false }
	, m_IsIdleRunFootClearance        { false }
	, m_IsRunIdleFootClearance        { false }
	, m_IsRunEntryClearanceCompare    { true }
	, m_IsRunStopClearanceCompare     { true }
#if _DEBUG
	, m_FootIKDebugEnabled            { false }
#endif
	, m_Combo                         { 0 }
	, m_CurrentUltValue               { 0.0f }
	, m_MaxUltValue                   { 10000.0f }
	, m_HasParryReactionTarget        { false }
	, m_ParryReactionTargetPos        { 0.0f, 0.0f, 0.0f }
	, m_ParryReactionTargetYawDeg     { 0.0f }
	, m_ParryReactionDuration         { 0.0f }
{
	char compare_env[4] = {};
	const DWORD compare_env_len = GetEnvironmentVariableA("SENZAN_DODGE_YAW_COMPARE", compare_env, 4);
	if (compare_env_len == 1 && compare_env[0] == '0')
	{
		m_IsDodgeYawCompare = false;
	}
	else if (compare_env_len > 1 || (compare_env_len == 1 && compare_env[0] != '1'))
	{
		m_IsDodgeYawCompare = false;
		OutputDebugStringA("SENZAN_DODGE_YAW_COMPARE: invalid value, disabled.\n");
	}

	m_IsCombatFootClearanceCompare = ReadClearanceCompare(
		"SENZAN_COMBAT_FOOT_CLEARANCE_COMPARE", "SENZAN_COMBAT_FOOT_CLEARANCE_COMPARE: invalid value, disabled.\n", m_IsCombatFootClearanceCompare);
	m_IsRunEntryClearanceCompare = ReadClearanceCompare(
		"SENZAN_RUN_ENTRY_CLEARANCE_COMPARE", "SENZAN_RUN_ENTRY_CLEARANCE_COMPARE: invalid value, disabled.\n", m_IsRunEntryClearanceCompare);
	m_IsRunStopClearanceCompare = ReadClearanceCompare(
		"SENZAN_RUN_STOP_CLEARANCE_COMPARE", "SENZAN_RUN_STOP_CLEARANCE_COMPARE: invalid value, disabled.\n", m_IsRunStopClearanceCompare);

	m_DamageCollider.SetMyMask(eCollisionGroup::PlayerDamage);
	m_DamageCollider.SetTargetMask(eCollisionGroup::EnemyAttack);

	m_AttackCollider.SetMyMask(eCollisionGroup::PlayerAttack);
	m_AttackCollider.SetTargetMask(eCollisionGroup::EnemyDamage);

	// パリィ判定(m_DamageColliderと同じ位置・大きさだが別物. Parry中のみ有効化する).
	m_ParryCollider.SetMyMask(eCollisionGroup::PlayerParry);
	m_ParryCollider.SetTargetMask(eCollisionGroup::EnemyAttack);
	m_ParryCollider.SetRadius(0.5f);
	m_ParryCollider.SetHeight(2.0f);
	m_ParryCollider.SetPositionOffset({ 0.0f, 1.0f, 0.0f });
	m_ParryCollider.SetActive(false);

	// 実体判定(Boss/Enemy実体との押し出し専用).
	SetBodyCollisionMasks(eCollisionGroup::PlayerBody, eCollisionGroup::EnemyBody | eCollisionGroup::StaticGeometry | eCollisionGroup::BossPush);

	SetFootMatchedStopEnabled(true);
	ChangeState(PlayerState::eID::Idle);

	// 失敗しうる初期化の後に登録する.
	if (CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>())
	{
		p_detector->RegisterCollider(m_ParryCollider);
	}
}

// 終了.
Player::~Player()
{
	if (CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>())
	{
		p_detector->UnregisterCollider(&m_ParryCollider);
	}
}

// ジャスト回避の残像を描画.
void Player::DrawJustDodgeAfterimages()
{
	if (MmdlActor* p_actor = GetMmdlActor()) { p_actor->DrawAfterimages(); }
}

// ジャスト回避の残像を開始.
void Player::StartJustDodgeAfterimages() noexcept
{
	if (MmdlActor* p_actor = GetMmdlActor()) { p_actor->StartAfterimages(1.25f); }
}

// 必殺技の残像を開始.
void Player::StartFinisherAfterimages(float Duration) noexcept
{
	if (MmdlActor* p_actor = GetMmdlActor()) { p_actor->StartFinisherAfterimages(Duration); }
}

// 必殺技の残像発生を設定.
void Player::SetFinisherAfterimageEmission(bool Enabled) noexcept
{
	if (MmdlActor* p_actor = GetMmdlActor()) { p_actor->SetFinisherAfterimageEmission(Enabled); }
}

// 残像を消去.
void Player::ClearJustDodgeAfterimages() noexcept
{
	if (MmdlActor* p_actor = GetMmdlActor()) { p_actor->ClearAfterimages(); }
}

// ジャスト回避後の反撃演出を開始.
void Player::StartJustDodgeCounterEffect(Boss* pTarget) noexcept
{
	ClearJustDodgeCounterEffect();
	if (!pTarget || pTarget != ServiceLocator::Get<Boss>()) { return; }
	if (!pTarget->GetHealth().IsAlive()) { return; }

	m_pJustDodgeCounterTarget = pTarget;
	m_IsJustDodgeCounterPending = true;
}

// 反撃演出を消去.
void Player::ClearJustDodgeCounterEffect() noexcept
{
	m_pJustDodgeCounterTarget = nullptr;
	m_JustDodgeCounterElapsed = 0.0f;
	m_IsJustDodgeCounterPending = false;
	if (ParticleSystem* p_particles = ServiceLocator::Get<ParticleSystem>()) { p_particles->ClearLegacyDodgeWave(); }
}

// 反撃演出を更新.
void Player::UpdateJustDodgeCounterEffect()
{
	if (!m_IsJustDodgeCounterPending) { return; }
	Boss* p_target{ m_pJustDodgeCounterTarget };
	// 対象が無効か、どちらかが死亡したら反撃演出を取り消す.
	if (!p_target || p_target != ServiceLocator::Get<Boss>() || !m_Health.IsAlive() ||
		!p_target->GetHealth().IsAlive()) {
		ClearJustDodgeCounterEffect();
		return;
	}

	const float dt{ GameTime::GetDeltaTime() };
	if (!std::isfinite(dt) || dt <= 0.0f) { return; }
	m_JustDodgeCounterElapsed += dt;
	if (m_JustDodgeCounterElapsed < 1.0f) { return; }

	// 発射できない場合も消費し、後のフレームへ持ち越さない.
	ClearJustDodgeCounterEffect();
	ParticleSystem* p_particles = ServiceLocator::Get<ParticleSystem>();
	if (!p_particles) { return; }
	const DirectX::XMFLOAT4 player_sphere = GetBodyFramingSphere();
	const DirectX::XMFLOAT4 boss_sphere = p_target->GetBodyFramingSphere();
	const auto valid_sphere = [](const DirectX::XMFLOAT4& Sphere) {
		return std::isfinite(Sphere.x) && std::isfinite(Sphere.y) && std::isfinite(Sphere.z) &&
			std::isfinite(Sphere.w) && Sphere.w > 0.0f;
	};
	if (!valid_sphere(player_sphere) || !valid_sphere(boss_sphere)) { return; }

	const float dx = boss_sphere.x - player_sphere.x;
	const float dz = boss_sphere.z - player_sphere.z;
	const float length_sq = dx * dx + dz * dz;
	if (!std::isfinite(length_sq) || length_sq <= 1e-6f) { return; }
	const float inv_length = 1.0f / std::sqrt(length_sq);
	const float extension = boss_sphere.w * 0.5f;
	const DirectX::XMFLOAT3 start{ player_sphere.x, player_sphere.y, player_sphere.z };
	const DirectX::XMFLOAT3 target{
		boss_sphere.x + dx * inv_length * extension,
		boss_sphere.y,
		boss_sphere.z + dz * inv_length * extension };
	if (!std::isfinite(target.x) || !std::isfinite(target.z)) { return; }
	// 現行モデルの胴体を基準に、三方向の弧を読める大きさへ合わせる.
	p_particles->StartLegacyDodgeWave(start, target, player_sphere.w * 2.5f);
}

#if _DEBUG
// 残像のデバッグ情報を取得.
bool Player::TryGetAfterimageDebugSample(size_t Slot, unsigned int& Serial, DirectX::XMFLOAT3& Position,
	float& Alpha, std::uint64_t& CpuPoseHash, std::uint64_t& UploadPoseHash) const noexcept
{
	if (const MmdlActor* p_actor = GetMmdlActor()) {
		return p_actor->TryGetAfterimageDebugSample(Slot, Serial, Position, Alpha, CpuPoseHash, UploadPoseHash);
	}
	return false;
}
#endif

// 更新.
void Player::Update()
{
	m_HasPreviousParryBlade = m_CurrentStateID == PlayerState::eID::Parry && m_ParryCollider.IsActive() &&
		TryGetBoneWorldPoint(PARRY_HAND, PARRY_BLADE_POINT, m_PreviousParryBlade);
	m_PreviousParryClip = m_HasPreviousParryBlade ? GetCurrentAnimationSeconds() : 0.0f;
	m_SwordParryEnd = -1.0f;
	if (m_IsDodgeYawCompare) { UpdateDodgeYawCompare(); }

	m_StateMachine.Update();
	const PlayerState::eID pre_late_state = m_CurrentStateID;
	m_StateMachine.LateUpdate();
	UpdateFootAnimationSettings();

	// 回避終端では、新しい攻撃の移動tickまで時計を進めない.
	if (pre_late_state == PlayerState::eID::DodgeExecute && m_CurrentStateID == PlayerState::eID::AttackCombo_0)
	{
		SkipNextAnimationAdvance();
	}

	const bool normal_attack = m_CurrentStateID == PlayerState::eID::AttackCombo_0 ||
		m_CurrentStateID == PlayerState::eID::AttackCombo_1 || m_CurrentStateID == PlayerState::eID::AttackCombo_2;
	SetAttackProfile(normal_attack || m_CurrentStateID == PlayerState::eID::SpecialMove ?
		AttackProfile::PlayerSwords : AttackProfile::Default);
	Character::Update();
	// 刀が接触した姿勢から補正をほどき、右腕を元の切り返しへ戻す.
	if (m_CurrentStateID == PlayerState::eID::Parry && m_SwordParryContactSeconds >= 0.0f)
	{
		constexpr float RELEASE_SECONDS{ 0.16f };
		m_SwordParryReleaseElapsed += GameTime::GetUnscaledDeltaTime();
		const float t{ std::clamp((m_SwordParryReleaseElapsed - SwordParryImpact::CLASH_HOLD_SECONDS) /
			RELEASE_SECONDS, 0.0f, 1.0f) };
		const float weight{ 1.0f - t * t * (3.0f - 2.0f * t) };
		DirectX::XMFLOAT3 point{};
		if (weight > 0.0f && TryGetBoneWorldPoint(PARRY_HAND, PARRY_BLADE_POINT, point))
		{
			point = { std::lerp(point.x, m_SwordParryPoint.x, weight),
				std::lerp(point.y, m_SwordParryPoint.y, weight), std::lerp(point.z, m_SwordParryPoint.z, weight) };
			// 当たった直後に上体が押され、踏ん張った姿勢を残してから反動を解く.
			const float brace_elapsed{ m_SwordParryReleaseElapsed - SwordParryImpact::IMPACT_STOP_SECONDS };
			const float quick{ std::clamp(brace_elapsed / 0.032f, 0.0f, 1.0f) };
			const float recover{ std::clamp((brace_elapsed - 0.032f) / 0.058f, 0.0f, 1.0f) };
			const float tilt{ DirectX::XMConvertToRadians((18.0f * quick * (2.0f - quick) -
				9.0f * recover * recover * (3.0f - 2.0f * recover)) * weight) };
			const DirectX::XMFLOAT3 impulse{ m_SwordParryLeanAxis.x * tilt, 0.0f, m_SwordParryLeanAxis.z * tilt };
			const MmdlActor::SwordRecoil recoil{ {}, 0.0f, 0.0f, impulse, &PARRY_SPINE };
#if _DEBUG
			DirectX::XMFLOAT3 head_before{}, foot_before{};
			const bool trace_recoil{ ::GetEnvironmentVariableW(L"SENZAN_QA_RUN_ID", nullptr, 0) > 0 &&
				TryGetBoneWorldPoint("player_Head", {}, head_before) && TryGetBoneWorldPoint("player_Foot_R", {}, foot_before) };
#endif
			if (auto* p_actor = GetMmdlActor()) { p_actor->AimSwordAt(PARRY_HAND, PARRY_BLADE_POINT, point, 0.0f, &recoil); }
#if _DEBUG
			DirectX::XMFLOAT3 head_after{}, foot_after{};
			if (trace_recoil && TryGetBoneWorldPoint("player_Head", {}, head_after) &&
				TryGetBoneWorldPoint("player_Foot_R", {}, foot_after))
			{
				std::fprintf(stdout, "sword_parry_receive,%.6f,%.6f,%.6f,%.6f,%.6f\n",
					m_SwordParryReleaseElapsed, head_after.x - head_before.x, head_after.y - head_before.y, head_after.z - head_before.z,
					std::hypot(foot_after.x - foot_before.x, foot_after.y - foot_before.y, foot_after.z - foot_before.z));
			}
#endif
#if _DEBUG
			if (::GetEnvironmentVariableW(L"SENZAN_QA_RUN_ID", nullptr, 0) > 0 &&
				TryGetBoneWorldPoint(PARRY_HAND, PARRY_BLADE_POINT, point))
			{
				std::fprintf(stdout, "sword_parry_player_pose,%.6f,%.6f,%.6f,%.6f,%.6f\n",
					m_SwordParryReleaseElapsed, GetCurrentAnimationSeconds(), point.x, point.y, point.z);
			}
#endif
		}
	}
	UpdateDamageColliderPose();

	ProcessAttackHits(); // 攻撃ヒット時のコンボ/ゲージ加算と画面揺れ(コンボフロー用).
	if (!m_Health.IsAlive() || m_CurrentStateID == PlayerState::eID::KnockBack || m_CurrentStateID == PlayerState::eID::SpecialMove) {
		ClearJustDodgeAfterimages();
		ClearJustDodgeCounterEffect();
	}
	else {
		UpdateJustDodgeCounterEffect();
	}
}


// この一組だけ、刀身と身体の最初の接触を同じ時間軸で照合する.
void Player::ResolveBossSwordParry(const Boss& Attacker)
{
	if (m_CurrentStateID != PlayerState::eID::Parry || HasParryReactionTarget() ||
		!m_ParryCollider.IsActive() || !m_DamageCollider.IsActive() || !GetHealth().IsAlive() ||
		Attacker.GetCurrentStateID() != BossState::eID::Attack || m_SwordParryEnd < 0.0f) { return; }

	const auto& weapon{ Attacker.GetPrimaryAttackCollider() };
	if (!weapon.IsActive() || !weapon.IsSampledTracePending()) { return; }
	const auto samples{ weapon.GetSampledTrace() };
	if (samples.empty() || samples.front().BossAttack1ClipSeconds < 0.0f) { return; }

	// 振り込む刃へ右刀を先に寄せ、成立したフレームだけ手首が飛ぶのを抑える.
	if (m_HasPreviousParryBlade && m_SwordParryEnd >= 1.0f)
	{
		const float boss_clip{ Attacker.GetCurrentAnimationSeconds() };
		constexpr float APPROACH_START{ 2.25f };
		constexpr float APPROACH_END{ 2.35f };
		if (boss_clip > APPROACH_START && boss_clip < APPROACH_END)
		{
			auto* p_actor{ GetMmdlActor() };
			CapsuleCollider::SegmentSample target{};
			DirectX::XMFLOAT3 original{};
			if (p_actor && TryGetBoneWorldPoint(PARRY_HAND, PARRY_BLADE_POINT, original) &&
				Attacker.TrySampleBossSwordTraceSegment("boss_attack1", APPROACH_END, Attacker.GetTransform(), 1.0f, target))
			{
				const float t{ (boss_clip - APPROACH_START) / (APPROACH_END - APPROACH_START) };
				const float weight{ 0.7f * t * t * (3.0f - 2.0f * t) };
				const DirectX::XMFLOAT3 point{ std::lerp(original.x, target.ParryBladePoint.x, weight),
					std::lerp(original.y, target.ParryBladePoint.y, weight), std::lerp(original.z, target.ParryBladePoint.z, weight) };
				if (p_actor->CanAimSwordAt(PARRY_HAND, PARRY_BLADE_POINT, point, 0.25f)) {
					p_actor->AimSwordAt(PARRY_HAND, PARRY_BLADE_POINT, point, 0.0f);
				}
			}
		}
	}

	const std::uint32_t attack_id{ weapon.GetActivationId() };
	const auto history{ m_ProcessedAttackIds.find(weapon.GetAttackSource()) };
	if ((history != m_ProcessedAttackIds.end() && history->second >= attack_id) ||
		m_LastParriedAttack.MatchesThrough(&weapon, attack_id, m_LastParriedAttackEndId)) { return; }

	auto* p_coordinator{ ServiceLocator::Get<CombatCoordinator>() };
	auto* p_actor{ GetMmdlActor() };
	if (!p_coordinator || !p_actor) { return; }
	const float delta{ GameTime::GetUnscaledDeltaTime() };
	if (!std::isfinite(delta) || delta <= 0.0f) { return; }

	constexpr float EDGE_RADIUS{ 0.006f }; // 試作で使った表面許容差0.012を二つの刃に分ける.
	constexpr float MAX_WRIST_TRAVEL{ 0.48f }; // 接触プレビューと同じワールド単位.
	const float begin{ m_HasPreviousParryBlade ? 0.0f : 1.0f };
	const float end{ m_SwordParryEnd };
	if (end < begin) { return; }

	DirectX::XMFLOAT3 original{};
	if (!TryGetBoneWorldPoint(PARRY_HAND, PARRY_BLADE_POINT, original)) { return; }
	const auto previous{ m_HasPreviousParryBlade ? m_PreviousParryBlade : original };
	if (end < 1.0f) { original = previous; }
	std::array<SwordParrySweep::Sample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> edge{};
	for (std::size_t index{}; index < samples.size(); ++index)
	{
		const auto& sample{ samples[index] };
		edge[index] = { sample.ParryBladePoint, sample.ParryBladePoint, EDGE_RADIUS, sample.FrameFraction };
	}
	const auto current_edge{ std::span{ edge.data(), samples.size() } };

	// 身体に先に触れていた同一の攻撃は、腕が届いても止めない.
	const auto body{ CollisionMath::TestBossAttack1BodyContact(weapon, m_DamageCollider) };
	const SwordParrySweep::Contact body_time{ {}, {}, body.FrameFractionLower, body.FrameFraction, body.IsHit };

	// 元の手の軌道と、腕の長さを保って到達できる候補を同じ時刻区間で調べる.
	const SwordParrySweep::Sample start{ previous, previous, EDGE_RADIUS, 0.0f };
	const SwordParrySweep::Sample finish{ original, original, EDGE_RADIUS, 1.0f };
	const SwordParrySweep::Sample original_track[]{ SwordParrySweep::At(start, finish, begin), SwordParrySweep::At(start, finish, end) };
	auto earliest{ SwordParrySweep::FirstContact(current_edge, original_track) };
	for (const auto& sample : current_edge)
	{
		if (sample.Fraction < begin || sample.Fraction > end ||
			!p_actor->CanAimSwordAt(PARRY_HAND, PARRY_BLADE_POINT, sample.Start, MAX_WRIST_TRAVEL)) { continue; }
		const SwordParrySweep::Sample corrected[]{ original_track[0], sample };
		const auto hit{ SwordParrySweep::FirstContact(current_edge, corrected) };
		if (hit.Hit && (!earliest.Hit || hit.Upper < earliest.Upper)) { earliest = hit; }
	}
	const bool blade_first{ SwordParrySweep::BladeWins(earliest, body_time, delta) };
#if _DEBUG
	if (::GetEnvironmentVariableW(L"SENZAN_QA_RUN_ID", nullptr, 0) > 0)
	{
		std::fprintf(stdout, "sword_parry_candidate,%u,%.6f,%.9f,%.9f,%d\n", attack_id,
			samples.back().BossAttack1ClipSeconds, earliest.Hit ? earliest.Upper : -1.0f,
			body_time.Hit ? body_time.Upper : -1.0f, static_cast<int>(blade_first));
	}
#endif
	if (!blade_first ||
		!p_actor->CanAimSwordAt(PARRY_HAND, PARRY_BLADE_POINT, earliest.Point, MAX_WRIST_TRAVEL)) { return; }

	const auto clip_end{ std::lower_bound(samples.begin(), samples.end(), earliest.Upper,
		[](const auto& sample, float Fraction) { return sample.FrameFraction < Fraction; }) };
	if (clip_end == samples.end()) { return; }
	const auto& last{ *clip_end };
	const auto& first{ clip_end == samples.begin() ? last : *(clip_end - 1) };
	const float interval{ last.FrameFraction - first.FrameFraction };
	const float alpha{ interval > 0.0f ? (earliest.Upper - first.FrameFraction) / interval : 0.0f };
	const float boss_time{ std::lerp(first.BossAttack1ClipSeconds, last.BossAttack1ClipSeconds, alpha) };
	const float clip_now{ GetCurrentAnimationSeconds() };
	const float player_time{ begin == 1.0f ? clip_now : std::lerp(m_PreviousParryClip,
		end < 1.0f ? m_PreviousParryClip : clip_now, earliest.Upper) };

	const auto player_pos{ GetPosition() }, boss_pos{ Attacker.GetPosition() };
	const float dx{ player_pos.x - boss_pos.x }, dz{ player_pos.z - boss_pos.z };
	const float length{ std::hypot(dx, dz) };
	const DirectX::XMFLOAT3 side{ length > 1.0e-5f ? dz / length : 1.0f, 0.0f,
		length > 1.0e-5f ? -dx / length : 0.0f };
	const SwordParryImpact impact{ earliest.Point, side, earliest.Upper, boss_time, player_time, attack_id };

	// 成立時刻の姿勢を作り、描画する刀が接点まで届いた場合だけ成功させる.
	SetCurrentFrame(player_time * 30.0f);
	p_actor->RefreshBonePose();
	DirectX::XMFLOAT3 before{}, after{};
	if (TryGetBoneWorldPoint(PARRY_HAND, PARRY_BLADE_POINT, before) &&
		p_actor->CanAimSwordAt(PARRY_HAND, PARRY_BLADE_POINT, impact.Point, MAX_WRIST_TRAVEL))
	{
		p_actor->AimSwordAt(PARRY_HAND, PARRY_BLADE_POINT, impact.Point, 0.0f);
	}
	const bool posed{ TryGetBoneWorldPoint(PARRY_HAND, PARRY_BLADE_POINT, after) };
	const float error{ std::hypot(after.x - impact.Point.x, after.y - impact.Point.y, after.z - impact.Point.z) };
	if (!posed || error > EDGE_RADIUS)
	{
		SetCurrentFrame(clip_now * 30.0f);
		p_actor->RefreshBonePose();
		return;
	}
	m_SwordParryPoint = impact.Point;
	// 後ろへ押される力に、受け腕へ荷重が寄る横成分を加える.
	constexpr float SIDE_LEAN{ 0.65f };
	const float axis_scale{ 1.0f / std::hypot(1.0f, SIDE_LEAN) };
	m_SwordParryLeanAxis = { (impact.Side.x - SIDE_LEAN * impact.Side.z) * axis_scale, 0.0f,
		(impact.Side.z + SIDE_LEAN * impact.Side.x) * axis_scale };
	m_SwordParryReleaseElapsed = 0.0f;

	// 成立を記録してから演出へ渡すため、同じIDのダメージや成功通知を再送しない.
	NotifyParriedAttack(impact.AttackId, &weapon);
#if _DEBUG
	if (::GetEnvironmentVariableW(L"SENZAN_QA_RUN_ID", nullptr, 0) > 0)
	{
		std::fprintf(stdout, "sword_parry_success,%u,%.9f,%.9f,%.9f,%.6f,%.6f,%.6f,%.9f\n",
			impact.AttackId, impact.FrameFraction, impact.BossClipSeconds, impact.PlayerClipSeconds,
			impact.Point.x, impact.Point.y, impact.Point.z, error);
	}
#endif
	m_SwordParryContactSeconds = impact.PlayerClipSeconds;
	p_coordinator->OnSwordParrySuccess(impact);
	AddUltValue(100.0f * ComboMultiplier(), PlayerAccess::ComboEconomyKey{});
	if (auto* p_particles = ServiceLocator::Get<ParticleSystem>())
	{
		// 火花の面をカメラへ向け、刃が重なる一瞬の接点を見せる.
		auto normal{ impact.Side };
		if (auto* p_cameras = ServiceLocator::Get<CameraManager>()) {
			if (const auto* p_camera = p_cameras->GetActive()) { normal = p_camera->GetForward(); }
		}
		for (const float roll : { 0.0f, DirectX::XM_PI / 3.0f, -DirectX::XM_PI / 3.0f })
		{
			p_particles->SpawnSlash(impact.Point, normal, roll, 0.43f, 0.078f,
				{ 1.0f, 0.83f, 0.42f, 1.0f }, 0.035f);
		}
	}
}

// 足IKと足沈み補正を現在のステートに合わせる.
void Player::UpdateFootAnimationSettings()
{
	IMesh* p_mesh{ GetAttachedMesh() };
	if (!p_mesh) { return; }

	bool foot_ik_enabled{ false };
#if _DEBUG
	foot_ik_enabled = m_FootIKDebugEnabled &&
		(m_CurrentStateID == PlayerState::eID::Run || m_CurrentStateID == PlayerState::eID::Idle);
#endif
	p_mesh->SetFootIKEnabled(foot_ik_enabled);

	// 接地中のステート遷移だけ足沈みを補正する.
	const float position_y = GetPosition().y;
	const bool on_ground = position_y == 0.0f;
	const bool combat_foot_clearance =
		m_IsCombatFootClearanceCompare &&
		m_IsRunAttackFootClearance &&
		m_CurrentStateID == PlayerState::eID::AttackCombo_0 &&
		on_ground;
	// 走り始めの足沈み.
	const bool run_entry_clearance =
		m_IsRunEntryClearanceCompare &&
		m_IsIdleRunFootClearance &&
		m_CurrentStateID == PlayerState::eID::Run &&
		on_ground;
	// 止まり際の足沈み.
	const bool run_stop_clearance =
		m_IsRunStopClearanceCompare &&
		m_IsRunIdleFootClearance &&
		m_CurrentStateID == PlayerState::eID::Idle &&
		on_ground;
	SetBlendFootClearance(combat_foot_clearance || run_entry_clearance || run_stop_clearance, position_y);
}

// 被弾とパリィの判定位置を更新.
void Player::UpdateDamageColliderPose()
{
	DirectX::XMFLOAT3 offset{ 0.0f, 1.0f, 0.0f };
	DirectX::XMFLOAT3 waist{};
	const MmdlActor* p_actor = GetMmdlActor();
	if (p_actor && p_actor->TryGetBoneModelPosition("player_Wast", waist))
	{
		// player.msknのバインド位置. 押し出し用Bodyは骨へ追従させない.
		constexpr DirectX::XMFLOAT3 bind_waist{ -0.0578360f, 0.9703830f, -0.0213830f };
		const DirectX::XMVECTOR delta = DirectX::XMVectorSubtract(
			DirectX::XMLoadFloat3(&waist), DirectX::XMLoadFloat3(&bind_waist));
		const DirectX::XMMATRIX to_collider = GetMeshWorldTransform().GetMatrix() *
			DirectX::XMMatrixRotationY(-GetTransform().Rotation.y);
		DirectX::XMFLOAT3 displacement{};
		DirectX::XMStoreFloat3(&displacement, DirectX::XMVector3TransformNormal(delta, to_collider));
		if (std::isfinite(displacement.x) && std::isfinite(displacement.y) && std::isfinite(displacement.z))
		{
			offset.x += displacement.x;
			offset.y += displacement.y;
			offset.z += displacement.z;
		}
	}
	m_DamageCollider.SetPositionOffset(offset);
	m_ParryCollider.SetPositionOffset(offset);
}

// 回避時の表示角度を更新.
void Player::UpdateDodgeYawCompare()
{
	const float dt{ GameTime::GetDeltaTime() };
	if (dt <= 0.0f || !std::isfinite(dt)) { return; }

	// 遷移先でも減衰を続け、解除時の向きの跳びを避ける.
	m_DodgeYawElapsedSec = (std::min)(m_DodgeYawElapsedSec + dt, DODGE_YAW_BLEND_SEC);

	const float u      = m_DodgeYawElapsedSec / DODGE_YAW_BLEND_SEC;
	const float smooth = u * u * (3.0f - 2.0f * u);
	m_DodgeYawOffsetRad = m_DodgeYawSeedRad * (1.0f - smooth);

	if (m_DodgeYawElapsedSec >= DODGE_YAW_BLEND_SEC)
	{
		m_DodgeYawOffsetRad = 0.0f;
		m_DodgeYawSeedRad   = 0.0f;
	}
}

// 描画用の姿勢を取得.
Transform Player::GetMeshWorldTransform() const
{
	Transform drawn_transform = GetTransform();
	drawn_transform.Rotation.y += DirectX::XMConvertToRadians(m_ModelFrontOffsetDeg);
	if (m_IsDodgeYawCompare) { drawn_transform.Rotation.y += m_DodgeYawOffsetRad; }
	return drawn_transform;
}

#if _DEBUG
// 判定形状を描画.
void Player::DrawDebugColliders() const
{
	Character::DrawDebugColliders();
	if (IMesh* p_mesh{ GetAttachedMesh() }) { p_mesh->DrawFootIKDebug(); }
	DrawColliderDebug(m_ParryCollider, { 0.1f, 1.0f, 0.2f }); // パリィ判定=緑.
}
#endif

// 被弾時の処理.
void Player::OnDamaged(const HitEvent& Event)
{
	// 被弾すると勢い(コンボ)はリセットされるが、必殺ゲージは保持する
	// (「今の勢い」と「溜めた資源」を区別する設計).
	ResetCombo(PlayerAccess::ComboEconomyKey{});
	if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
		if (CameraBase* p_camera = p_camera_manager->GetActive()) {
			// 旧Scale3での実効振幅0.5を現在の縮尺へ合わせる.
			const float intensity = (0.5f / 3.0f) * std::fabs(GetTransform().Scale.y);
			p_camera->Shake(intensity, 0.5f);
		}
	}
	// 攻撃元から離れる方向へ吹き飛ばす. 接触点は足元を通り過ぎる場合がある.
	DirectX::XMFLOAT3 direction{ 0.0f, 0.0f, 1.0f };
	{
		const DirectX::XMFLOAT3& my_pos = GetPosition();
		const float dir_x = my_pos.x - Event.AttackOrigin.x;
		const float dir_z = my_pos.z - Event.AttackOrigin.z;
		const float length_sq = dir_x * dir_x + dir_z * dir_z;

		if (length_sq > 1e-6f) {
			const float inv_length = 1.0f / std::sqrtf(length_sq);
			direction = { dir_x * inv_length, 0.0f, dir_z * inv_length };
		}
		else {
			// 攻撃元と水平位置が同じ場合は法線の逆へ吹き飛ぶ.
			const float normal_x = -Event.Normal.x;
			const float normal_z = -Event.Normal.z;
			const float length = std::sqrtf(normal_x * normal_x + normal_z * normal_z);
			if (length > 1e-6f) {
				direction = { normal_x / length, 0.0f, normal_z / length };
			}
		}
	}

	// 旧版の初速を現在のモデルサイズに合わせる.
	const float scale = std::fabs(GetTransform().Scale.y);
	const float horizontal_speed = KNOCKBACK_HORIZONTAL_SPEED_PER_SCALE * scale;
	m_KnockBackVelocity = {
		direction.x * horizontal_speed,
		KNOCKBACK_VERTICAL_SPEED_PER_SCALE * scale,
		direction.z * horizontal_speed };

	ChangeState(PlayerState::eID::KnockBack);
}

// 攻撃命中時の処理.
void Player::ProcessAttackHits()
{
	// 両方の攻撃判定から命中を集計する.
	for (const CapsuleCollider* p_attack : { &m_AttackCollider, &m_SecondaryAttackCollider })
	{
		const auto& events = p_attack->GetCollisionEvents();
		for (size_t index = 0; index < events.size(); ++index)
		{
			const CollisionInfo& info = events[index];
			if (!info.IsHit || info.SelfActivationId == 0) { continue; }

			// 同一スイング中の重なりで複数回加算しないよう、有効化IDで重複を排除する.
			const auto it = m_ProcessedHitAttackIds.find(info.OtherCollider);
			if (it != m_ProcessedHitAttackIds.end() && it->second >= info.SelfActivationId) { continue; }
			bool duplicate = false;
			// 現在の命中より前だけを調べ、先に処理した剣を優先する.
			for (const CapsuleCollider* p_earlier : {&m_AttackCollider, &m_SecondaryAttackCollider})
			{
				const auto& previous = p_earlier->GetCollisionEvents();
				const size_t limit = p_earlier == p_attack ? index : previous.size();
				for (size_t earlier = 0; earlier < limit; ++earlier)
				{
					if (previous[earlier].IsHit && previous[earlier].OtherCollider == info.OtherCollider &&
						previous[earlier].SelfActivationId == info.SelfActivationId) { duplicate = true; break; }
				}
				if (duplicate || p_earlier == p_attack) { break; }
			}
			if (duplicate) { continue; }

			// Bossの抽選列とは共有しない.
			static thread_local std::mt19937 combo_random{ std::random_device{}() };
			const float combo_gain_max = std::max(3.0f, 6.0f * static_cast<float>(GetCombo()) / 100.0f);
			std::uniform_real_distribution<float> combo_gain_distribution{ 3.0f, combo_gain_max };
			const int combo_gain = static_cast<int>(combo_gain_distribution(combo_random));
			AddCombo(std::min(combo_gain, 999 - GetCombo()), PlayerAccess::ComboEconomyKey{});
			AddUltValue(static_cast<float>(GetCombo()), PlayerAccess::ComboEconomyKey{});

			if (ParticleSystem* p_particles = ServiceLocator::Get<ParticleSystem>()) {
				float spatial_scale = std::fabs(GetTransform().Scale.y) / 3.0f;
				bool is_red = false;
				if (Boss* p_boss = ServiceLocator::Get<Boss>()) {
					const Transform& boss_transform = p_boss->GetTransform();
					spatial_scale = std::fabs(boss_transform.Scale.y) / 7.0f;
					const DirectX::XMMATRIX rotation = DirectX::XMMatrixRotationRollPitchYawFromVector(DirectX::XMLoadFloat3(&boss_transform.Rotation));
					const DirectX::XMVECTOR forward = DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rotation);
					const DirectX::XMFLOAT3 attack_center = p_attack->GetPosition();
					const DirectX::XMVECTOR direction = DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&attack_center), DirectX::XMLoadFloat3(&boss_transform.Position));
					// 旧Hit2_Backは正面側(dot>=0)で赤になる.
					is_red = DirectX::XMVectorGetX(DirectX::XMVector3Dot(forward, direction)) >= 0.0f;
				}
				p_particles->SpawnLegacyHitEffect(info.ContactPoint, spatial_scale, is_red);
			}

			SoundEventEditor::PlayCombatEvent("attack_hit"); // Sound Eventで定義されていればSE再生.

			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogInfo("Attack Hit! Combo=" + std::to_string(GetCombo())
					+ " Ult=" + std::to_string(GetCurrentUltValue()));
			}

			// 画面揺れ(コンボ数に応じて強くなる. 上限付き).
			if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>())
			{
				if (CameraBase* p_camera = p_camera_manager->GetActive())
				{
					const float intensity = std::min(SHAKE_BASE_INTENSITY + GetCombo() * SHAKE_PER_COMBO, SHAKE_MAX_INTENSITY);
					p_camera->Shake(intensity, 0.12f);
				}
			}
		}
	}
	// 全判定の集計後にIDを更新し、同フレーム内の複数IDを取りこぼさない.
	for (const CapsuleCollider* p_attack : {&m_AttackCollider, &m_SecondaryAttackCollider})
	{
		for (const CollisionInfo& info : p_attack->GetCollisionEvents())
		{
			if (!info.IsHit || info.SelfActivationId == 0) { continue; }
			std::uint32_t& accepted = m_ProcessedHitAttackIds[info.OtherCollider];
			accepted = (std::max)(accepted, info.SelfActivationId);
		}
	}
}

// ステートを変更.
void Player::ChangeState(PlayerState::eID Id)
{
	const PlayerState::eID previous = m_CurrentStateID;
	switch (Id)
	{
	case PlayerState::eID::Idle:
		m_StateMachine.ChangeState(GetIdleStatePool().AcquireShared(this));
		break;

	case PlayerState::eID::Run:
		m_StateMachine.ChangeState(GetRunStatePool().AcquireShared(this));
		break;

	case PlayerState::eID::AttackCombo_0:
		m_StateMachine.ChangeState(std::make_shared<PlayerState::AttackCombo_0>(this));
		break;

	case PlayerState::eID::AttackCombo_1:
		m_StateMachine.ChangeState(std::make_shared<PlayerState::AttackCombo_1>(this));
		break;

	case PlayerState::eID::AttackCombo_2:
		m_StateMachine.ChangeState(std::make_shared<PlayerState::AttackCombo_2>(this));
		break;

	case PlayerState::eID::Parry:
		m_StateMachine.ChangeState(std::make_shared<PlayerState::Parry>(this));
		break;

	case PlayerState::eID::DodgeExecute:
	{
		float saved_display_yaw = 0.0f;
		if (m_IsDodgeYawCompare) { saved_display_yaw = GetTransform().Rotation.y + m_DodgeYawOffsetRad; }

		m_StateMachine.ChangeState(std::make_shared<PlayerState::DodgeExecute>(this));

		if (m_IsDodgeYawCompare)
		{
			const float delta = saved_display_yaw - GetTransform().Rotation.y;
			m_DodgeYawOffsetRad  = std::atan2f(std::sinf(delta), std::cosf(delta));
			m_DodgeYawSeedRad    = m_DodgeYawOffsetRad;
			m_DodgeYawElapsedSec = 0.0f;
		}
		break;
	}

	case PlayerState::eID::KnockBack:
		m_StateMachine.ChangeState(std::make_shared<PlayerState::KnockBack>(this));
		break;

	case PlayerState::eID::SpecialMove:
		m_StateMachine.ChangeState(std::make_shared<PlayerState::SpecialMove>(this));
		break;

	default:
		return;
	}

	// Enter後に遷移前後のステートを記録する.
	m_IsRunAttackFootClearance = (previous == PlayerState::eID::Run && Id == PlayerState::eID::AttackCombo_0);
	m_IsIdleRunFootClearance = (previous == PlayerState::eID::Idle && Id == PlayerState::eID::Run);
	m_IsRunIdleFootClearance = (previous == PlayerState::eID::Run && Id == PlayerState::eID::Idle);
	m_CurrentStateID = Id;
}
