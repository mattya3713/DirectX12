#include "Boss.h"
#include <algorithm>
#include <filesystem>

#include <cmath>
#if _DEBUG
#include <cstdio>
#endif

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/00_Idle/Idle.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/10_Move/Move.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/20_Attack/Attack.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/21_Attack2/Attack2.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "99_Utility/Ragdoll/RagdollDefinition.h"
#include "10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/22_BeamAttack/BeamAttack.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/23_JumpAttack/JumpAttack.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/24_SpinAttack/SpinAttack.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/25_MoveContinue/MoveContinue.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossLaser.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossShout.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossSpin.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/26_Shout/Shout.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/27_JumpOnly/JumpOnly.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/28_Throwing/Throwing.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Projectile/LegacySnowball.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Projectile/LegacySnowballMotion.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/40_Collision/CollisionDetector.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/30_Dead/Dead.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/40_ParryReaction/ParryReaction.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "99_Utility/Event/EventBus.h"
#include "99_Utility/Debug/Imgui/SoundEventEditor.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

#if _DEBUG
const std::string* Boss::GetDebugAnimationClip() const noexcept
{
	const MmdlActor* p_actor = GetMmdlActor();
	if (!p_actor) { return nullptr; }
	const int index = p_actor->GetCurrentClipIndex();
	const auto& clips = p_actor->GetClips();
	return index >= 0 && static_cast<std::size_t>(index) < clips.size() ? &clips[static_cast<std::size_t>(index)].Name : nullptr;
}
#endif

namespace {
	// Enemyの既定値(4.0/10.0/2.5/20.0)より大柄・広範囲(仮値. 専用攻撃パターン実装時に見直す).
	constexpr float BOSS_MOVE_SPEED   = 3.0f;
	constexpr float BOSS_AGGRO_RANGE  = 15.0f;
	constexpr float BOSS_ATTACK_RANGE = 3.0f;
	constexpr float BOSS_LOSE_RANGE   = 30.0f;
	constexpr float JUST_DODGE_SLOW_SCALE = 0.1f;
	constexpr float JUST_DODGE_SLOW_DURATION = 1.25f;
	constexpr DirectX::XMFLOAT3 BOSS_BIND_WAIST{ 0.030064f, 1.209948f, 0.040041f }; // boss.msknの腰の基準位置.

	/**********************************************************
	* @brief        : 有効なレーザー判定へ発射形状を反映する.
	* @param[in,out]: Collider レーザーの判定.
	* @param[in]    : Shape    反映する形状.
	**********************************************************/
	void ApplyLaserShape(CapsuleCollider& Collider, const LegacyBossLaser::Shape& Shape) noexcept
	{
		Collider.SetRadius(Shape.Radius);
		Collider.SetHeight(Shape.Height);
		Collider.SetPositionOffset({ 0.0f, 0.0f, Shape.ForwardOffset });
		Collider.SetAttackAmount(CombatTuning::Get().BeamAmount);
		Collider.SetActive(true);
	}
}

// 初期化.
Boss::Boss(float HPMultiplier)
	: Enemy                          { BOSS_MOVE_SPEED, BOSS_AGGRO_RANGE, BOSS_ATTACK_RANGE, BOSS_LOSE_RANGE }
	, m_Ragdoll                      {}
	, m_StateMachine                 { this }
	, m_LaserCollider                { &GetTransform() }
	, m_ShoutCollider                { &GetTransform() }
	, m_ShoutWindupProgress          { -1.0f }
	, m_JumpOnlyTransform            {}
	, m_JumpOnlyCollider             { &m_JumpOnlyTransform }
	, m_Snowballs                    {}
	, m_IsJumpOnlyVisible            { true }
	, m_JumpOnlyWarning              {}
	, m_CurrentStateID               { BossState::eID::None }
	, m_JustDodgeSlowRemaining       { 0.0f }
	, m_IsJustDodgeAttackCancelled   { false }
	, m_JustDodgeCancelledState      { BossState::eID::None }
	, m_PendingStaggerKnockBack      { 0.0f, 0.0f, 0.0f }
	, m_SwordParryImpact             {}
	, m_SwordParryElapsed            { 0.0f }
{
	// Enemy()が登録したOnDeathはEnemy自身の(Bossからは使わない)StateMachine<Enemy>を
	// 動かすものなので、Boss専用StateMachineを動かすものに差し替える.
	SetOnDeath([this]() {
		CancelSnowballs();
		ChangeState(BossState::eID::Dead);

		// EventBusデモ: 既存OnDeathコールバックの隣で同じ死亡通知を配信する
		// (既存コールバックの置き換えではなく共存. 本格導入は別タスク).
		if (EventBus* p_event_bus = ServiceLocator::Get<EventBus>()) {
			p_event_bus->Publish(BossDefeatedEvent{ this });
		}
	});

	const float hp_multiplier = std::isfinite(HPMultiplier) ? std::clamp(HPMultiplier, 0.5f, 1.0f) : 1.0f;
	const float max_hp = 3000.0f * hp_multiplier;
	m_Health.SetMaxHP(max_hp);
	m_Health.SetHP(max_hp);

	// 撃破シーケンス用: 通常攻撃ではHP最大値の5%未満へ下がらない(仮値. 最後の一撃は必殺のみ).
	m_Health.SetMinHP(m_Health.GetMaxHP() * 0.05f);

	// 判定サイズはモデルのScaleに追従しない.
	m_DamageCollider.SetRadius(1.25f);
	m_DamageCollider.SetHeight(5.0f);
	m_DamageCollider.SetPositionOffset({ 0.0f, 2.5f, 0.0f });
	m_BodyCollider.SetRadius(1.25f);
	m_BodyCollider.SetHeight(5.0f);
	m_BodyCollider.SetPositionOffset({ 0.0f, 2.5f, 0.0f });
	m_LaserCollider.SetMyMask(eCollisionGroup::EnemyAttack);
	m_LaserCollider.SetTargetMask(eCollisionGroup::PlayerDamage);
	m_LaserCollider.SetActive(false);
	m_ShoutCollider.SetMyMask(eCollisionGroup::BossPush);
	m_ShoutCollider.SetTargetMask(eCollisionGroup::PlayerBody);
	m_ShoutCollider.SetActive(false);
	m_JumpOnlyCollider.SetMyMask(eCollisionGroup::EnemyAttack);
	m_JumpOnlyCollider.SetTargetMask(eCollisionGroup::PlayerDamage);
	m_JumpOnlyCollider.SetRadius(LegacyBossJumpOnly::Radius);
	m_JumpOnlyCollider.SetHeight(LegacyBossJumpOnly::Height);
	m_JumpOnlyCollider.SetAttackAmount(LegacyBossJumpOnly::Amount);
	m_JumpOnlyCollider.SetActive(false);
	ChangeState(BossState::eID::Idle);

	if (CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>())
	{
		try
		{
			p_detector->RegisterCollider(m_LaserCollider);
			p_detector->RegisterCollider(m_ShoutCollider);
			p_detector->RegisterCollider(m_JumpOnlyCollider);
		}
		catch (...)
		{
			// 途中で失敗した場合は登録済みの判定を解除する.
			p_detector->UnregisterCollider(&m_LaserCollider);
			p_detector->UnregisterCollider(&m_ShoutCollider);
			p_detector->UnregisterCollider(&m_JumpOnlyCollider);
			throw;
		}
	}
}

Boss::~Boss()
{
	if (CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>())
	{
		p_detector->UnregisterCollider(&m_LaserCollider);
		p_detector->UnregisterCollider(&m_ShoutCollider);
		p_detector->UnregisterCollider(&m_JumpOnlyCollider);
	}
}

void Boss::SetAttackColliderActive(bool Active) noexcept
{
	Character::SetAttackColliderActive(Active);
	if (!Active) {
		m_LaserCollider.SetActive(false);
		m_ShoutCollider.SetActive(false);
		SetShoutWindupProgress(-1.0f);
		m_JumpOnlyCollider.SetActive(false);
		SetJumpOnlyPresentation(true, {});
	}
}

void Boss::SetJumpOnlyColliderActive(bool Active, float FrameFraction) noexcept
{
	m_JumpOnlyCollider.SetActive(Active);
	if (!Active) { return; }
	m_JumpOnlyTransform = GetTransform();
	CapsuleCollider::SegmentSample sample{};
	DirectX::XMVECTOR start{}, end{};
	m_JumpOnlyCollider.GetSegment(start, end);
	DirectX::XMStoreFloat3(&sample.Start, start);
	DirectX::XMStoreFloat3(&sample.End, end);
	sample.Radius = m_JumpOnlyCollider.GetRadius();
	sample.FrameFraction = FrameFraction;
	sample.SourceActivationId = m_JumpOnlyCollider.GetActivationId();
	m_JumpOnlyCollider.SetSampledTrace(std::span<const CapsuleCollider::SegmentSample>{ &sample, 1 });
}

void Boss::SetJumpOnlyMotionBreak(const Transform& Before, const Transform& After, float FrameFraction) noexcept
{
	const MmdlActor* p_actor = GetMmdlActor();
	const auto damage_pose = [this,p_actor](const Transform& Owner, const char* Clip, float Seconds) {
		CapsuleCollider::Pose pose{{Owner.Position.x,Owner.Position.y+2.5f,Owner.Position.z},
			m_DamageCollider.GetRadius(),m_DamageCollider.GetHeight()};
		DirectX::XMFLOAT3 waist{}, unused{};
		if (p_actor && p_actor->TrySampleUnblendedBoneSegment(Clip,"boss_Wast",Seconds,{},{},waist,unused))
		{
			Transform mesh = Owner;
			mesh.Rotation.y += DirectX::XM_PI;
			DirectX::XMFLOAT3 displacement{};
			DirectX::XMStoreFloat3(&displacement,DirectX::XMVector3TransformNormal(DirectX::XMVectorSubtract(
				DirectX::XMLoadFloat3(&waist),DirectX::XMLoadFloat3(&BOSS_BIND_WAIST)),mesh.GetMatrix()));
			pose.Center.x += displacement.x; pose.Center.y += displacement.y; pose.Center.z += displacement.z;
		}
		return pose;
	};
	const float source_seconds = p_actor ? p_actor->GetCurrentAnimationDurationSeconds() : 0.0f;
	m_DamageCollider.SetMotionBreak(damage_pose(Before,"boss_jump_attack1",source_seconds),
		damage_pose(After,"boss_jump_attack2",0.0f),FrameFraction);
	const CapsuleCollider::Pose body_before{{Before.Position.x,Before.Position.y+2.5f,Before.Position.z},
		m_BodyCollider.GetRadius(),m_BodyCollider.GetHeight()};
	const CapsuleCollider::Pose body_after{{After.Position.x,After.Position.y+2.5f,After.Position.z},
		m_BodyCollider.GetRadius(),m_BodyCollider.GetHeight()};
	m_BodyCollider.SetMotionBreak(body_before,body_after,FrameFraction);
	// 移動前の接触で再出現先から押し戻さない. 被弾結果はそのまま消費する.
	m_BodyCollider.ClearCollisionEvents();
}

void Boss::ClearAnimationCrossFade() noexcept
{
	if (MmdlActor* p_actor = GetMmdlActor()) { p_actor->ClearAnimationCrossFade(); }
}

void Boss::Draw()
{
	if (m_IsJumpOnlyVisible) { Enemy::Draw(); }
	for (const auto& snowball : m_Snowballs) { if (snowball) { snowball->Draw(); } }
}

void Boss::PrepareSnowballs(MmdlRenderer& Renderer)
{
	for (auto& snowball : m_Snowballs) { if (!snowball) { snowball = std::make_unique<LegacySnowball>(Renderer); } }
}

bool Boss::LaunchSnowball()
{
	DirectX::XMFLOAT3 spawn = GetPosition();
	spawn.y += LegacySnowballMotion::SpawnHeight;
	for (auto& snowball : m_Snowballs) {
		if (snowball && !snowball->IsActive()) { return snowball->Launch(spawn, GetTargetPos()); }
	}
	return false;
}

bool Boss::TryReflectSnowball(const ColliderBase* pSource) noexcept
{
	for (auto& snowball : m_Snowballs) {
		if (snowball && &snowball->GetAttackCollider() == pSource) { return snowball->TryReflect(); }
	}
	return false;
}

void Boss::CancelSnowballs() noexcept
{
	for (auto& snowball : m_Snowballs) { if (snowball) { snowball->Cancel(); } }
}

void Boss::SetShoutElapsed(float Elapsed, float Duration) noexcept
{
	const LegacyBossShout::Shape shape = LegacyBossShout::Sample(Elapsed, Duration);
	if (!shape.Active) { m_ShoutCollider.SetActive(false); return; }
	m_ShoutCollider.SetRadius(shape.Radius);
	m_ShoutCollider.SetHeight(shape.Radius);
	m_ShoutCollider.SetPositionOffset({0,shape.CenterHeight,0});
	m_ShoutCollider.SetAttackAmount(0.0f);
	m_ShoutCollider.SetActive(true);
}

void Boss::SetLaserAttackElapsed(float Elapsed, float Duration) noexcept
{
	m_LaserCollider.ClearVerticalSweep();
	const LegacyBossLaser::Shape shape = LegacyBossLaser::Sample(Elapsed, Duration);
	if (!shape.Active) { m_LaserCollider.SetActive(false); return; }
	ApplyLaserShape(m_LaserCollider, shape);
}

void Boss::SetLaserAttackInterval(float Begin, float End, float Duration) noexcept
{
	if (!std::isfinite(Begin) || !std::isfinite(End) || !std::isfinite(Duration) || Duration <= 0.0f)
	{
		m_LaserCollider.SetActive(false);
		return;
	}
	const float begin = std::clamp(Begin, 0.0f, Duration), end = std::clamp(End, 0.0f, Duration);
	if (end <= begin) { m_LaserCollider.SetActive(false); return; }
	const LegacyBossLaser::Shape from = LegacyBossLaser::Sample(begin, Duration, true);
	const LegacyBossLaser::Shape to = LegacyBossLaser::Sample(end, Duration, true);
	ApplyLaserShape(m_LaserCollider, to);
	const Transform& transform = GetTransform();
	const DirectX::XMFLOAT3 start{
		transform.Position.x + std::sin(transform.Rotation.y) * from.ForwardOffset,
		transform.Position.y,
		transform.Position.z + std::cos(transform.Rotation.y) * from.ForwardOffset };
	m_LaserCollider.SetVerticalSweep({start,from.Radius,from.Height});
}

// 必殺撃破成立用: HP下限を無視してHPを0へ直接設定する.
// NOTE: SetHPはOnDeathコールバックを通らないため、撃破成立イベントと
//       Dead状態への遷移は撃破シーケンス基盤(MainScene)側が責任を持つ.
void Boss::ForceKill()
{
	CancelSnowballs();
	m_Health.SetHP(0.0f);
}

// ジャスト回避の残り時間に合わせて、本体を更新する.
void Boss::Update()
{
	const float world_delta_time = GameTime::GetDeltaTime();
	const bool is_slowing = std::isfinite(world_delta_time) && world_delta_time > 0.0f && m_JustDodgeSlowRemaining > 0.0f;
	float delta_scale = 1.0f;
	if (is_slowing) {
		const float slow_part = std::min(world_delta_time, m_JustDodgeSlowRemaining);
		delta_scale = (world_delta_time - slow_part + slow_part * JUST_DODGE_SLOW_SCALE) / world_delta_time;
		m_JustDodgeSlowRemaining = std::max(0.0f, m_JustDodgeSlowRemaining - world_delta_time);
	}
	const bool is_just_dodge_ending = is_slowing && m_JustDodgeSlowRemaining == 0.0f;
	const float saved_yaw = GetTransform().Rotation.y;

	if (is_slowing) {
		GameTime::ScopedDeltaScale delta_scale_scope{ delta_scale };
		UpdateCombatAndPose(is_slowing, saved_yaw);
	}
	else {
		UpdateCombatAndPose(is_slowing, saved_yaw);
	}
	if (is_just_dodge_ending && m_Health.IsAlive()) {
		// 旧Bossの最大HP比を使う.
		m_Health.ApplyDamage(m_Health.GetMaxHP() * (50.0f / 20000.0f));
	}
	for (auto& snowball : m_Snowballs) { if (snowball) { snowball->Update(); } }
}

// ステートと本体の判定を更新する.
void Boss::UpdateCombatAndPose(bool IsSlowing, float SavedYaw)
{
	m_StateMachine.Update();
	m_StateMachine.LateUpdate();

	const bool is_cancelled_state = m_IsJustDodgeAttackCancelled && m_CurrentStateID == m_JustDodgeCancelledState;
	if (m_IsJustDodgeAttackCancelled && !is_cancelled_state) {
		m_IsJustDodgeAttackCancelled = false;
	}
	else if (is_cancelled_state) {
		SetAttackColliderActive(false);
		if (IsSlowing) {
			Transform transform = GetTransform();
			transform.Rotation.y = SavedYaw;
			SetTransform(transform);
		}
	}

	AttackProfile profile = AttackProfile::Default;
	switch (m_CurrentStateID)
	{
	case BossState::eID::Attack:
	case BossState::eID::Attack2:
		profile = AttackProfile::BossSword;
		break;
	case BossState::eID::SpinAttack:
		profile = AttackProfile::BossSpin;
		break;
	case BossState::eID::JumpAttack:
		profile = AttackProfile::BossLanding;
		break;
	default: break;
	}
	SetAttackProfile(profile);
	// 旧Parry_Faiも被弾を防ぎ、成功報酬を得る.
	m_AttackCollider.SetTargetMask(m_CurrentStateID == BossState::eID::SpinAttack ? LegacyBossSpin::Targets :
		eCollisionGroup::PlayerDamage | eCollisionGroup::PlayerParry);
	Character::Update(); // Enemy::Update()は使わない(Enemy側の未使用StateMachineを動かさない).
	if (m_SwordParryImpact) {
		const float previous_elapsed{ m_SwordParryElapsed };
		m_SwordParryElapsed += GameTime::GetUnscaledDeltaTime();
		ApplySwordParryPose();

		// 刃が離れ始めたフレームだけ通常カメラを揺らす.
		if (m_SwordParryImpact && previous_elapsed <= SwordParryImpact::CLASH_HOLD_SECONDS &&
			m_SwordParryElapsed > SwordParryImpact::CLASH_HOLD_SECONDS)
		{
			constexpr float RELEASE_SHAKE_INTENSITY{ 0.17f };
			constexpr float RELEASE_SHAKE_SECONDS{ 0.085f };
			if (auto* p_cameras = ServiceLocator::Get<CameraManager>()) {
				if (auto* p_camera = p_cameras->GetActive()) {
					p_camera->ShakeIndependent(RELEASE_SHAKE_INTENSITY, RELEASE_SHAKE_SECONDS);
				}
			}
		}
	}
	UpdateDamageColliderPose();

	// 死亡時ラグドールの物理ステップ(Active中のみ進行する).
	if (m_Ragdoll.IsActive()) {
		m_Ragdoll.Update(GameTime::GetDeltaTime());
	}
}

// 腰の姿勢に合わせて被弾判定を移す.
void Boss::UpdateDamageColliderPose()
{
	DirectX::XMFLOAT3 offset{ 0.0f, 2.5f, 0.0f };
	DirectX::XMFLOAT3 waist{};
	const MmdlActor* p_actor = GetMmdlActor();
	if (p_actor && p_actor->TryGetBoneModelPosition("boss_Wast", waist))
	{
		// boss.msknのバインド位置. 押し出し用Bodyは骨へ追従させない.
		const DirectX::XMVECTOR delta = DirectX::XMVectorSubtract(
			DirectX::XMLoadFloat3(&waist), DirectX::XMLoadFloat3(&BOSS_BIND_WAIST));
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
}

bool Boss::TryBeginJustDodge(const ColliderBase* pSourceAttack) noexcept
{
	const bool owned_sword = pSourceAttack == &m_AttackCollider && m_AttackCollider.IsActive();
	const bool owned_laser = pSourceAttack == &m_LaserCollider && m_LaserCollider.IsActive();
	const bool owned_drop = pSourceAttack == &m_JumpOnlyCollider && m_JumpOnlyCollider.IsActive();
	if ((!owned_sword && !owned_laser && !owned_drop) || !m_Health.IsAlive() || m_JustDodgeSlowRemaining != 0.0f) {
		return false;
	}

	m_JustDodgeSlowRemaining = JUST_DODGE_SLOW_DURATION;
	m_JustDodgeCancelledState = m_CurrentStateID;
	m_IsJustDodgeAttackCancelled = true;
	SetAttackColliderActive(false);
	return true;
}

void Boss::ChangeState(BossState::eID Id)
{
	switch (Id)
	{
	case BossState::eID::Idle:
		m_StateMachine.ChangeState(std::make_shared<BossState::Idle>(this));
		break;

	case BossState::eID::Move:
		m_StateMachine.ChangeState(std::make_shared<BossState::Move>(this));
		break;

	case BossState::eID::Attack:
		m_StateMachine.ChangeState(std::make_shared<BossState::Attack>(this));
		break;

	case BossState::eID::Attack2:
		m_StateMachine.ChangeState(std::make_shared<BossState::Attack2>(this));
		break;

	case BossState::eID::BeamAttack:
		m_StateMachine.ChangeState(std::make_shared<BossState::BeamAttack>(this));
		break;

	case BossState::eID::JumpAttack:
		m_StateMachine.ChangeState(std::make_shared<BossState::JumpAttack>(this));
		break;

	case BossState::eID::SpinAttack:
		m_StateMachine.ChangeState(std::make_shared<BossState::SpinAttack>(this));
		break;

	case BossState::eID::MoveContinue:
		m_StateMachine.ChangeState(std::make_shared<BossState::MoveContinue>(this));
		break;
	case BossState::eID::Shout:
		m_StateMachine.ChangeState(std::make_shared<BossState::Shout>(this));
		break;
	case BossState::eID::JumpOnly:
		m_StateMachine.ChangeState(std::make_shared<BossState::JumpOnly>(this));
		break;
	case BossState::eID::Throwing:
		m_StateMachine.ChangeState(std::make_shared<BossState::Throwing>(this));
		break;

	case BossState::eID::Dead:
		m_StateMachine.ChangeState(std::make_shared<BossState::Dead>(this));
		break;

	default:
		return;
	}

	m_CurrentStateID = Id;
}

// 死亡時ラグドールを起動する(Boss撃破演出. 二重呼び出し安全).
bool Boss::ActivateDeathRagdoll()
{
	static RagdollDefinition s_Definition = RagdollDefinition::CreateBossDefault();
	static bool s_TuningLoaded = false;

	if (m_Ragdoll.IsActive()) { return true; }

#if _DEBUG
	// 調整値の保存/読込(初回のみ. Data\Json\Ragdoll配下のJSONを手編集して調整できる).
	if (!s_TuningLoaded)
	{
		s_TuningLoaded = true;
		const std::filesystem::path tuning_path = "Data\\Json\\Ragdoll\\boss_default.json";
		std::error_code ec;
		std::filesystem::create_directories(tuning_path.parent_path(), ec);
		if (!s_Definition.LoadJson(tuning_path))
		{
			s_Definition.SaveJson(tuning_path); // 既定値を書き出しておく.
		}
	}
#endif

	m_Ragdoll.SetDefinition(&s_Definition);

	// 実ボーンワールド位置からの引き継ぎ(取得できないボーンはBoss位置で代用).
	std::vector<DirectX::XMFLOAT3> pose(s_Definition.Bones.size(), GetPosition());
	for (size_t i = 0; i < pose.size(); ++i)
	{
		DirectX::XMFLOAT3 bone_pos{};
		if (TryGetBoneWorldPosition(s_Definition.Bones[i].BoneName, bone_pos))
		{
			pose[i] = bone_pos;
		}
		else
		{
			pose[i].y += 1.0f + static_cast<float>(i) * 0.4f;
		}
	}
	return m_Ragdoll.Activate(pose);
}

void Boss::EnterParryReaction(const DirectX::XMFLOAT3& TargetPosition, float TargetYawDeg, float Duration,
	bool IsProjectile, const SwordParryImpact* pImpact)
{
	m_SwordParryImpact = pImpact ? std::optional{ *pImpact } : std::nullopt;
	m_SwordParryElapsed = 0.0f;
	m_PendingStaggerKnockBack = { 0.0f, 0.0f, 0.0f }; // 前回硬直の未消費な吹き飛び要求を持ち越さない.

	const bool delayed_reaction = IsProjectile || m_CurrentStateID == BossState::eID::JumpAttack;
	const char* p_pause_clip = nullptr;
	float pause_seconds = 0.0f;
	if (m_CurrentStateID == BossState::eID::Attack) {
		p_pause_clip = "boss_attack1";
		pause_seconds = pImpact ? pImpact->BossClipSeconds : 2.360f;
	}
	else if (m_CurrentStateID == BossState::eID::JumpAttack) {
		p_pause_clip = "boss_jump_attack2";
		pause_seconds = 0.918f;
	}
	else if (IsProjectile && m_CurrentStateID == BossState::eID::Throwing) {
		p_pause_clip = "boss_beem2";
		pause_seconds = 0.918f;
	}
	m_StateMachine.ChangeState(std::make_shared<BossState::ParryReaction>(this, TargetPosition, TargetYawDeg, Duration,
		delayed_reaction, p_pause_clip, pause_seconds, pImpact ? SwordParryImpact::CLASH_HOLD_SECONDS + SwordParryImpact::REBOUND_SECONDS :
		BossState::ParryReaction::DEFAULT_FREEZE_SECONDS));
	m_CurrentStateID = BossState::eID::ParryReaction;
	if (pImpact) { ClearAnimationCrossFade(); ApplySwordParryPose(); }
	if (m_Health.IsAlive()) {
		// 旧Bossの最大HP比を使う.
		m_Health.ApplyDamage(m_Health.GetMaxHP() * (250.0f / 20000.0f));
	}
}


// 接点を残して刃先を跳ね上げ、遅れて腕と上体を引く.
void Boss::ApplySwordParryPose()
{
	if (!m_SwordParryImpact) { return; }
	const auto& impact{ *m_SwordParryImpact };
	if (m_CurrentStateID != BossState::eID::ParryReaction ||
		std::abs(GetCurrentAnimationSeconds() - impact.BossClipSeconds) > 0.0001f)
	{
		m_SwordParryImpact.reset();
		return;
	}
	auto* p_actor{ GetMmdlActor() };
	if (!p_actor) { return; }
	constexpr float TIP_RISE{ 0.075f };
	const auto smooth = [](float Value) noexcept {
		const float t{ std::clamp(Value, 0.0f, 1.0f) };
		return t * t * (3.0f - 2.0f * t);
	};
	const float release{ m_SwordParryElapsed - SwordParryImpact::CLASH_HOLD_SECONDS };
	const float tip{ smooth(release / TIP_RISE) };
	const float arm{ smooth((release - 0.030f) / 0.145f) };
	const float torso{ smooth((release - 0.055f) / 0.145f) };
	const float settle{ smooth((release - TIP_RISE) / (SwordParryImpact::REBOUND_SECONDS - TIP_RISE)) };

	// 刃先の勢いが先に抜け、遅れて柄と肩が引かれる. 最後に刃先だけ少し落ちる.
	const float distance{ 0.36f * arm };
	const DirectX::XMFLOAT3 point{ impact.Point.x + impact.Side.x * distance,
		impact.Point.y + 0.10f * arm - 0.06f * settle, impact.Point.z + impact.Side.z * distance };
	// 刀が組み合っている間は接点を支点に刃をわずかに押し込み、解放時に外へ返す.
	constexpr float BRACE_ANGLE{ -DirectX::XM_PI * 6.0f / 180.0f };
	const float brace_elapsed{ m_SwordParryElapsed - SwordParryImpact::IMPACT_STOP_SECONDS };
	const float bend{ BRACE_ANGLE * smooth(brace_elapsed / SwordParryImpact::BRACE_SECONDS) };
	const float yaw{ std::lerp(bend, DirectX::XMConvertToRadians(28.0f), tip) -
		DirectX::XMConvertToRadians(7.0f) * settle };
	const MmdlActor::SwordRecoil recoil{ BOSS_SWORD_END,
		DirectX::XMConvertToRadians(24.0f * tip - 13.0f * settle), DirectX::XMConvertToRadians(11.0f * torso), {}, nullptr };
	p_actor->AimSwordAt("boss_Hand_R", BOSS_PARRY_BLADE_POINT, point, yaw, release > 0.0f ? &recoil : nullptr);
#if _DEBUG
	if (::GetEnvironmentVariableW(L"SENZAN_QA_RUN_ID", nullptr, 0) > 0)
	{
		DirectX::XMFLOAT3 edge{};
		if (TryGetBoneWorldPoint("boss_Hand_R", BOSS_PARRY_BLADE_POINT, edge))
		{
			std::fprintf(stdout, "sword_parry_boss,%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",
				impact.AttackId, m_SwordParryElapsed, edge.x, edge.y, edge.z, point.x, point.y, point.z);
			DirectX::XMFLOAT3 tip_point{}, grip{};
			if (TryGetBoneWorldPoint("boss_Hand_R", BOSS_SWORD_END, tip_point) &&
				TryGetBoneWorldPoint("boss_Hand_R", {}, grip)) {
				std::fprintf(stdout, "sword_parry_recoil,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",
					m_SwordParryElapsed, tip_point.x, tip_point.y, tip_point.z, grip.x, grip.y, grip.z, recoil.TorsoRadians);
			}
		}
	}
#endif
}

#if _DEBUG
// ラグドール中のボディとJointをワイヤー表示する.
void Boss::DrawDebugColliders() const
{
	Character::DrawDebugColliders();
	DrawColliderDebug(m_LaserCollider, { 1.0f, 0.15f, 0.15f });
	DrawColliderDebug(m_ShoutCollider, { 0.1f, 0.8f, 1.0f });
	DrawColliderDebug(m_JumpOnlyCollider, { 1.0f, 0.25f, 0.05f });
	for (const auto& snowball : m_Snowballs) {
		if (snowball) { DrawColliderDebug(snowball->GetAttackCollider(), {1.0f, 0.35f, 0.1f}); }
	}

	if (!m_Ragdoll.IsActive()) { return; }

	DebugColliderRenderer* p_renderer = ServiceLocator::Get<DebugColliderRenderer>();
	if (!p_renderer) { return; }

	const DirectX::XMFLOAT3 body_color = { 0.2f, 1.0f, 0.4f };
	const DirectX::XMFLOAT3 joint_color = { 1.0f, 0.9f, 0.2f };

	const auto& states = m_Ragdoll.GetBodyStates();
	for (const auto& body : states)
	{
		p_renderer->RegisterCapsule(
			{ body.Position.x, body.Position.y - 0.15f, body.Position.z },
			{ body.Position.x, body.Position.y + 0.15f, body.Position.z },
			0.12f, body_color);
	}

	// Joint: 親子間を細いカプセルで表示する.
	const auto& parents = m_Ragdoll.GetParentIndices();
	for (size_t i = 0; i < parents.size() && i < states.size(); ++i)
	{
		const int parent = parents[i];
		if (parent < 0 || parent >= static_cast<int>(states.size())) { continue; }

		p_renderer->RegisterCapsule(states[static_cast<size_t>(parent)].Position,
			states[i].Position, 0.03f, joint_color);
	}
}
#endif

// 硬直中に攻撃を命中させられた時の「決まった!」演出(通常ヒットより大きく吹き飛び、専用SE. Player::OnDamagedと同じ方向計算).
void Boss::OnDamaged(const HitEvent& Event)
{
	// 硬直中以外はノーリアクション(パリィ成立の利得は硬直中のヒットだけに付く).
	if (m_CurrentStateID != BossState::eID::ParryReaction) { return; }

	// 吹き飛び方向(接触点から離れる水平方向が最も確実. Normalはフォールバック扱い).
	DirectX::XMFLOAT3 direction{ 0.0f, 0.0f, 1.0f };
	{
		const DirectX::XMFLOAT3 my_pos = GetPosition();
		const float dir_x = my_pos.x - Event.ContactPoint.x;
		const float dir_z = my_pos.z - Event.ContactPoint.z;
		const float length_sq = dir_x * dir_x + dir_z * dir_z;

		if (length_sq > 1e-6f) {
			const float inv_length = 1.0f / std::sqrtf(length_sq);
			direction = { dir_x * inv_length, 0.0f, dir_z * inv_length };
		}
		else {
			const float normal_x = -Event.Normal.x;
			const float normal_z = -Event.Normal.z;
			const float length = std::sqrtf(normal_x * normal_x + normal_z * normal_z);
			if (length > 1e-6f) {
				direction = { normal_x / length, 0.0f, normal_z / length };
			}
		}
	}

	const float speed = CombatTuning::Get().ParryStaggerKnockBackSpeed;
	m_PendingStaggerKnockBack = { direction.x * speed, 0.0f, direction.z * speed };

	SoundEventEditor::PlayCombatEvent("attack_hit_stagger"); // Sound Eventで定義されていればSE再生.
}
