#include "Player.h"

#include <cmath>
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
