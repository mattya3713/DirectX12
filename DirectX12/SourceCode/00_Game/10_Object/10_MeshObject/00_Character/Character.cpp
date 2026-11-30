#include "Character.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/ActionTimelineSettings.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossSpin.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossStomp.h"
#include "00_Game/40_Collision/CollisionDetector.h"
#include "00_Game/60_Combat/CombatEvents.h"
#include "00_Game/20_UI/ScreenTextEvents.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "10_Ggraphic/20_Render/Particle/ParticleSystem.h"
#include "99_Utility/Event/EventBus.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	using ActionTimelineSettings::PLAYER_RIGHT_START;
	using ActionTimelineSettings::PLAYER_RIGHT_END;
	using ActionTimelineSettings::PLAYER_RIGHT_RADIUS;
	using ActionTimelineSettings::PLAYER_LEFT_START;
	using ActionTimelineSettings::PLAYER_LEFT_END;
	using ActionTimelineSettings::PLAYER_LEFT_RADIUS;
	constexpr float BOSS_SWORD_RADIUS=0.2924399f;

	// ダメージ表示の整数範囲を超えないようにする.
	int DamageForPopup(float Amount) noexcept
	{
		if (!std::isfinite(Amount)) { return 0; }
		const double value = std::clamp(static_cast<double>(Amount),
			static_cast<double>((std::numeric_limits<int>::min)()),
			static_cast<double>((std::numeric_limits<int>::max)()));
		return static_cast<int>(value);
	}
}

#if _DEBUG
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h"

#include <typeinfo>

namespace
{
	constexpr float SIZE_WARNING_RATIO_MIN = 0.5f;
	constexpr float SIZE_WARNING_RATIO_MAX = 2.0f;

	constexpr DirectX::XMFLOAT3 DAMAGE_COLLIDER_COLOR{ 0.0f, 0.4f, 1.0f }; // 被弾判定=青.
	constexpr DirectX::XMFLOAT3 ATTACK_COLLIDER_COLOR{ 1.0f, 0.15f, 0.15f }; // 攻撃判定=赤.
}
#endif

// 初期化.
Character::Character()
	: m_Health                  { 100.0f }
	, m_DamageCollider          { &GetTransform() }
	, m_AttackCollider          { &GetTransform() }
	, m_SecondaryAttackCollider { &GetTransform() }
	, m_BodyCollider            { &GetTransform() }
	, m_ProcessedAttackIds      { }
	, m_AttackProfile           { AttackProfile::Default }
	, m_AttackTraceEndPosition  { }
	, m_AcceptedAttacks         { }
	, m_RightSwordRadiusScale   { 1.0f }
	, m_RightSwordShift         { 0.0f }
	, m_LeftSwordRadiusScale    { 1.0f }
	, m_LeftSwordShift          { 0.0f }
{
	m_DamageCollider.SetRadius(0.5f);
	m_DamageCollider.SetHeight(2.0f);
	m_DamageCollider.SetPositionOffset({ 0.0f, 1.0f, 0.0f });

	m_AttackCollider.SetRadius(1.0f);
	m_AttackCollider.SetHeight(2.0f);
	m_AttackCollider.SetPositionOffset({ 0.0f, 1.0f, 1.5f }); // 正面側に配置.
	m_AttackCollider.SetActive(false); // 攻撃系Stateが有効化するまで無効.
	m_SecondaryAttackCollider.SetActive(false);
	// 双剣が同時に触れても、一振りとして扱う.
	m_SecondaryAttackCollider.SetAttackSource(&m_AttackCollider);

	// 実体判定(押し出し専用). グループは派生クラスがSetBodyCollisionMasks()で設定する.
	m_BodyCollider.SetRadius(0.5f);
	m_BodyCollider.SetHeight(2.0f);
	m_BodyCollider.SetPositionOffset({ 0.0f, 1.0f, 0.0f });
	m_BodyCollider.SetActive(true); // 常時アクティブ(すり抜け防止用).

	if (CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>())
	{
		try
		{
			p_detector->RegisterCollider(m_DamageCollider);
			p_detector->RegisterCollider(m_AttackCollider);
			p_detector->RegisterCollider(m_SecondaryAttackCollider);
			p_detector->RegisterCollider(m_BodyCollider);
		}
		catch (...)
		{
			// 途中で失敗した場合は登録済みの判定を解除する.
			p_detector->UnregisterCollider(&m_DamageCollider);
			p_detector->UnregisterCollider(&m_AttackCollider);
			p_detector->UnregisterCollider(&m_SecondaryAttackCollider);
			p_detector->UnregisterCollider(&m_BodyCollider);
			throw;
		}
	}
}

// 終了.
Character::~Character()
{
	if (CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>())
	{
		p_detector->UnregisterCollider(&m_DamageCollider);
		p_detector->UnregisterCollider(&m_AttackCollider);
		p_detector->UnregisterCollider(&m_SecondaryAttackCollider);
		p_detector->UnregisterCollider(&m_BodyCollider);
	}
}

// 更新.
void Character::Update()
{
	MeshObject::Update();
	ProcessHits();
	ProcessBodyCollisions();
	// 押し出し・被弾反応後の位置へ描画も揃える. アニメーションは進めない.
	TrySyncMeshWorldTransform();
	UpdateWeaponColliders();
}

// 攻撃判定の形状を切り替える.
void Character::SetAttackProfile(AttackProfile Profile) noexcept
{
	if (m_AttackProfile == Profile) { return; }
	ClearAttackTrace();
	m_AttackProfile = Profile;
	m_SecondaryAttackCollider.SetActive(false);
	if (Profile == AttackProfile::Default)
	{
		m_AttackCollider.SetLocalAxis({ 0.0f, 1.0f, 0.0f });
		m_AttackCollider.SetRadius(1.0f);
		m_AttackCollider.SetHeight(2.0f);
		m_AttackCollider.SetPositionOffset({ 0.0f, 1.0f, 1.5f });
	}
}

// ボスの剣の軌跡を判定へ設定する.
bool Character::QueueBossSwordTrace(std::span<const CapsuleCollider::SegmentSample> Samples) noexcept
{
	SetAttackProfile(AttackProfile::BossSword);
	SetAttackColliderActive(true);
	if (!m_AttackCollider.SetSampledTrace(Samples)) { SetAttackColliderActive(false); return false; }
	m_AttackTraceEndPosition = GetPosition();
	return true;
}

// 回転攻撃の判定区間を開始する.
std::uint32_t Character::BeginBossSpinTraceWindow() noexcept
{
	SetAttackProfile(AttackProfile::BossSpin);
	SetAttackColliderActive(false);
	SetAttackColliderActive(true);
	return m_AttackCollider.GetActivationId();
}

// 回転攻撃の判定区間と軌跡を照合する.
bool Character::QueueBossSpinTrace(std::span<const CapsuleCollider::SegmentSample> Samples) noexcept
{
	SetAttackProfile(AttackProfile::BossSpin);
	SetAttackColliderActive(true);
	if (Samples.empty() || Samples.size() > CapsuleCollider::MAXIMUM_TRACE_SAMPLES) {
		SetAttackColliderActive(false);
		return false;
	}
	const std::uint32_t current_id{ m_AttackCollider.GetActivationId() };
	bool valid{ true };
	std::uint32_t previous_id{};
	for (const CapsuleCollider::SegmentSample& sample : Samples)
	{
		if (sample.SourceActivationId == 0 || sample.SourceActivationId < previous_id ||
			sample.SourceActivationId > current_id) { valid = false; break; }
		previous_id = sample.SourceActivationId;
	}
	if (!valid || !m_AttackCollider.SetSampledTrace(Samples)) { SetAttackColliderActive(false); return false; }
	m_AttackTraceEndPosition = GetPosition();
	return true;
}

bool Character::QueueBossLandingTrace(std::span<const CapsuleCollider::SegmentSample> Samples) noexcept
{
	SetAttackProfile(AttackProfile::BossLanding);
	SetAttackColliderActive(true);
	m_AttackCollider.SetTargetMask(LegacyBossStomp::Targets);
	if (!m_AttackCollider.SetSampledTrace(Samples)) { SetAttackColliderActive(false); return false; }
	m_AttackTraceEndPosition = GetPosition();
	return true;
}

std::uint32_t Character::BeginPlayerSwordTraceWindow() noexcept
{
	SetAttackProfile(AttackProfile::PlayerSwords);
	SetAttackColliderActive(false);
	SetAttackColliderActive(true);
	return m_AttackCollider.GetActivationId();
}

// 双剣判定の左右個別の半径倍率とオフセットを設定する.
void Character::SetPlayerSwordAdjustment(float RightRadiusScale, float RightShift,
	float LeftRadiusScale, float LeftShift) noexcept
{
	m_RightSwordRadiusScale = std::isfinite(RightRadiusScale) ? std::clamp(RightRadiusScale, 0.1f, 4.0f) : 1.0f;
	m_RightSwordShift       = std::isfinite(RightShift) ? std::clamp(RightShift, -1.0f, 1.0f) : 0.0f;
	m_LeftSwordRadiusScale  = std::isfinite(LeftRadiusScale) ? std::clamp(LeftRadiusScale, 0.1f, 4.0f) : 1.0f;
	m_LeftSwordShift        = std::isfinite(LeftShift) ? std::clamp(LeftShift, -1.0f, 1.0f) : 0.0f;
}

// 双剣判定の調整値を既定へ戻す.
void Character::ResetPlayerSwordAdjustment() noexcept
{
	m_RightSwordRadiusScale = 1.0f;
	m_RightSwordShift       = 0.0f;
	m_LeftSwordRadiusScale  = 1.0f;
	m_LeftSwordShift        = 0.0f;
}

bool Character::QueuePlayerSwordTrace(std::span<const CapsuleCollider::SegmentSample> Right,
	std::span<const CapsuleCollider::SegmentSample> Left) noexcept
{
	SetAttackProfile(AttackProfile::PlayerSwords);
	SetAttackColliderActive(true);
	bool valid = !Right.empty() && Right.size() == Left.size() && Right.size() <= CapsuleCollider::MAXIMUM_TRACE_SAMPLES;
	std::uint32_t previous_id = 0;
	for (size_t index = 0; valid && index < Right.size(); ++index)
	{
		valid = Right[index].FrameFraction == Left[index].FrameFraction &&
			Right[index].SourceActivationId == Left[index].SourceActivationId &&
			Right[index].SourceActivationId <= m_AttackCollider.GetActivationId() &&
			Right[index].SourceActivationId >= previous_id;
		previous_id = Right[index].SourceActivationId;
	}
	if (!valid || !m_AttackCollider.SetSampledTrace(Right) || !m_SecondaryAttackCollider.SetSampledTrace(Left))
	{
		SetAttackColliderActive(false);
		return false;
	}
	m_AttackTraceEndPosition = GetPosition();
	return true;
}

bool Character::TrySamplePlayerSwordTraceSegment(const std::string& ClipName, float Seconds, float BlendOffsetSeconds,
	const Transform& OwnerPose, float FrameFraction, CapsuleCollider::SegmentSample& OutRight,
	CapsuleCollider::SegmentSample& OutLeft) const
{
	if (!std::isfinite(FrameFraction) || FrameFraction < 0.0f || FrameFraction > 1.0f) { return false; }
	CapsuleCollider::SegmentSample right{}, left{};
	if (!TrySampleCrossFadedBoneWorldSegment(ClipName, "player_Hand_R", Seconds, BlendOffsetSeconds, OwnerPose,
		PLAYER_RIGHT_START, PLAYER_RIGHT_END, right.Start, right.End) ||
		!TrySampleCrossFadedBoneWorldSegment(ClipName, "player_Hand_L", Seconds, BlendOffsetSeconds, OwnerPose,
			PLAYER_LEFT_START, PLAYER_LEFT_END, left.Start, left.End)) { return false; }
	const float scale = (std::max)({std::fabs(OwnerPose.Scale.x),std::fabs(OwnerPose.Scale.y),std::fabs(OwnerPose.Scale.z)});
	if (!std::isfinite(scale) || scale <= 0.0f) { return false; }
	right.Radius = PLAYER_RIGHT_RADIUS * scale; left.Radius = PLAYER_LEFT_RADIUS * scale;
	right.FrameFraction = left.FrameFraction = FrameFraction;
	OutRight = right; OutLeft = left;
	return true;
}

bool Character::TrySampleBossSwordTraceSegment(const std::string& ClipName, float Seconds, const Transform& OwnerPose,
	float FrameFraction, CapsuleCollider::SegmentSample& Out) const
{
	if (!std::isfinite(FrameFraction) ||
		FrameFraction < 0.0f || FrameFraction > 1.0f) { return false; }
	CapsuleCollider::SegmentSample sample{};
	if (!TrySampleUnblendedBoneWorldSegment(ClipName, "boss_Hand_R", Seconds, OwnerPose,
		BOSS_SWORD_START, BOSS_SWORD_END, sample.Start, sample.End)) { return false; }
	if (ClipName == "boss_attack1")
	{
		DirectX::XMFLOAT3 unused{};
		if (!TrySampleUnblendedBoneWorldSegment(ClipName, "boss_Hand_R", Seconds, OwnerPose,
			BOSS_PARRY_BLADE_POINT, BOSS_PARRY_BLADE_POINT, sample.ParryBladePoint, unused)) { return false; }
		sample.BossAttack1ClipSeconds = Seconds;
	}
	sample.Radius = BOSS_SWORD_RADIUS * (std::max)({ std::fabs(OwnerPose.Scale.x), std::fabs(OwnerPose.Scale.y), std::fabs(OwnerPose.Scale.z) });
	if (!std::isfinite(sample.Radius) || sample.Radius <= 0.0f) { return false; }
	sample.FrameFraction = FrameFraction;
	Out = sample;
	return true;
}

bool Character::SetWorldSegment(CapsuleCollider& Collider, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End, float Radius) noexcept
{
	const DirectX::XMVECTOR start = DirectX::XMLoadFloat3(&Start);
	const DirectX::XMVECTOR end = DirectX::XMLoadFloat3(&End);
	const DirectX::XMVECTOR delta = DirectX::XMVectorSubtract(end, start);
	const float length = DirectX::XMVectorGetX(DirectX::XMVector3Length(delta));
	if (!std::isfinite(length) || length < 1.0e-5f || !std::isfinite(Radius) || Radius <= 0.0f) { return false; }
	const DirectX::XMMATRIX inverse_yaw = DirectX::XMMatrixRotationY(-GetTransform().Rotation.y);
	DirectX::XMFLOAT3 axis{};
	DirectX::XMStoreFloat3(&axis, DirectX::XMVector3TransformNormal(delta, inverse_yaw));
	if (!Collider.SetLocalAxis(axis)) { return false; }
	const DirectX::XMVECTOR center = DirectX::XMVectorScale(DirectX::XMVectorAdd(start, end), 0.5f);
	DirectX::XMFLOAT3 offset{};
	DirectX::XMStoreFloat3(&offset, DirectX::XMVector3TransformNormal(
		DirectX::XMVectorSubtract(center, DirectX::XMLoadFloat3(&GetTransform().Position)), inverse_yaw));
	Collider.SetPositionOffset(offset);
	Collider.SetRadius(Radius);
	Collider.SetHeight(length + 2.0f * Radius);
	return true;
}

bool Character::SetWeaponSegment(CapsuleCollider& Collider, const char* Bone, const DirectX::XMFLOAT3& Start,
	const DirectX::XMFLOAT3& End, float Radius, float RadiusScale, float Shift)
{
	DirectX::XMFLOAT3 world_start{}, world_end{};
	if (!TryGetBoneWorldSegment(Bone, Start, End, world_start, world_end)) { return false; }
	const DirectX::XMFLOAT3& scale = GetTransform().Scale;
	const float world_scale = std::max({ std::fabs(scale.x), std::fabs(scale.y), std::fabs(scale.z) });
	float adjusted_radius = Radius * world_scale;
	if (RadiusScale != 1.0f || Shift != 0.0f)
	{
		struct AdjustedSegment
		{
			DirectX::XMFLOAT3 Start;
			DirectX::XMFLOAT3 End;
			float Radius;
		};
		AdjustedSegment segment{ world_start, world_end, adjusted_radius };
		ActionTimelineSettings::AdjustSword(segment, RadiusScale, Shift);
		world_start = segment.Start;
		world_end = segment.End;
		adjusted_radius = segment.Radius;
	}
	return SetWorldSegment(Collider, world_start, world_end, adjusted_radius);
}

void Character::UpdateWeaponColliders()
{
	if (m_AttackProfile == AttackProfile::Default) { return; }
	m_SecondaryAttackCollider.SetMyMask(m_AttackCollider.GetMyMask());
	m_SecondaryAttackCollider.SetTargetMask(m_AttackCollider.GetTargetMask());
	m_SecondaryAttackCollider.SetAttackAmount(m_AttackCollider.GetAttackAmount());
	bool valid = false;
	if (m_AttackProfile == AttackProfile::PlayerSwords)
	{
		// 武器メッシュのHand空間で測った中心線と外径へ、現在ステートの調整値を反映.
		valid = SetWeaponSegment(m_AttackCollider, "player_Hand_R", PLAYER_RIGHT_START, PLAYER_RIGHT_END,
			PLAYER_RIGHT_RADIUS, m_RightSwordRadiusScale, m_RightSwordShift);
		const bool left_valid = SetWeaponSegment(m_SecondaryAttackCollider, "player_Hand_L", PLAYER_LEFT_START, PLAYER_LEFT_END,
			PLAYER_LEFT_RADIUS, m_LeftSwordRadiusScale, m_LeftSwordShift);
		m_SecondaryAttackCollider.SetActive(m_AttackCollider.IsActive() && valid && left_valid);
		valid = valid && left_valid;
	}
	else if (m_AttackProfile == AttackProfile::BossSword)
	{
		valid = SetWeaponSegment(m_AttackCollider, "boss_Hand_R",
			BOSS_SWORD_START, BOSS_SWORD_END, BOSS_SWORD_RADIUS);
	}
	else if (m_AttackProfile == AttackProfile::BossSpin)
	{
		valid = m_AttackCollider.SetLocalAxis({0.0f, 1.0f, 0.0f});
		m_AttackCollider.SetRadius(LegacyBossSpin::Radius);
		m_AttackCollider.SetHeight(LegacyBossSpin::Height);
		m_AttackCollider.SetPositionOffset({});
	}
	else
	{
		valid = m_AttackCollider.SetLocalAxis({0.0f, 1.0f, 0.0f});
		m_AttackCollider.SetRadius(LegacyBossStomp::Radius);
		m_AttackCollider.SetHeight(LegacyBossStomp::Height);
		m_AttackCollider.SetPositionOffset({0.0f, 0.0f, LegacyBossStomp::ForwardOffset});
	}
	if (!valid) { SetAttackColliderActive(false); return; }
	for (CapsuleCollider* p_collider : {&m_AttackCollider, &m_SecondaryAttackCollider})
	{
		if (!p_collider->IsSampledTracePending()) { continue; }
		const DirectX::XMFLOAT3 shift{GetPosition().x-m_AttackTraceEndPosition.x,
			GetPosition().y-m_AttackTraceEndPosition.y,GetPosition().z-m_AttackTraceEndPosition.z};
		if (shift.x!=0.0f || shift.y!=0.0f || shift.z!=0.0f)
		{
			std::array<CapsuleCollider::SegmentSample,CapsuleCollider::MAXIMUM_TRACE_SAMPLES> corrected{};
			const auto samples=p_collider->GetSampledTrace();
			for (std::size_t index=0; index<samples.size(); ++index)
			{
				corrected[index]=samples[index];
				const float t=corrected[index].FrameFraction;
				for (DirectX::XMFLOAT3* p_point : {&corrected[index].Start, &corrected[index].End, &corrected[index].ParryBladePoint})
				{
					p_point->x+=shift.x*t; p_point->y+=shift.y*t; p_point->z+=shift.z*t;
				}
			}
			if (!p_collider->SetSampledTrace({corrected.data(),samples.size()})) { SetAttackColliderActive(false); return; }
		}
	}
	m_AttackTraceEndPosition=GetPosition();
}

#if _DEBUG
void Character::Draw()
{
	MeshObject::Draw();

	const float local_height = GetLocalHeight();
	if (local_height <= 0.0f) { return; }

	const float expected_height = m_DamageCollider.GetHeight();
	if (expected_height <= 0.0f) { return; }

	const float world_height = local_height * GetTransform().Scale.y;
	const float ratio = world_height / expected_height;

	if (ratio < SIZE_WARNING_RATIO_MIN || ratio > SIZE_WARNING_RATIO_MAX)
	{
		const std::string window_title = std::string("Model Size Warning: ") + typeid(*this).name();
		ImGui::Begin(window_title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize);
		ImGui::TextColored(
			ImVec4(1.0f, 0.3f, 0.3f, 1.0f),
			ratio > 1.0f ? IMGUI_JP("モデルが大きすぎます。") : IMGUI_JP("モデルが小さすぎます。"));
		ImGui::Text("Height: %.2f / Expected: %.2f (x%.2f)", world_height, expected_height, ratio);
		ImGui::End();
	}
}

void Character::DrawDebugColliders() const
{
	DrawColliderDebug(m_DamageCollider, DAMAGE_COLLIDER_COLOR);
	DrawColliderDebug(m_AttackCollider, ATTACK_COLLIDER_COLOR);
	DrawColliderDebug(m_SecondaryAttackCollider, ATTACK_COLLIDER_COLOR);
}

void Character::DrawColliderDebug(const CapsuleCollider& Collider, const DirectX::XMFLOAT3& Color) const
{
	if (!Collider.IsActive()) { return; }

	DebugColliderRenderer* p_collider_renderer = ServiceLocator::Get<DebugColliderRenderer>();
	if (p_collider_renderer == nullptr) { return; }
	if (Collider.IsSampledTraceSet())
	{
		const auto samples=Collider.GetSampledTrace();
		const std::size_t stride=(std::max)(std::size_t{1},(samples.size()+7)/8);
		for (std::size_t index=0; index<samples.size(); index+=stride)
		{
			const auto& sample=samples[index];
			p_collider_renderer->RegisterCapsule(sample.Start,sample.End,sample.Radius,Color);
		}
		return;
	}

	// 実際の描画は行わず、DebugColliderRendererへ情報を登録するだけ
	// (描画はMainSceneのDraw末尾でDebugColliderRenderer::Draw()がまとめて行う).
	DirectX::XMVECTOR segment_start{}, segment_end{};
	Collider.GetSegment(segment_start, segment_end);
	DirectX::XMFLOAT3 start{};
	DirectX::XMFLOAT3 end{};
	DirectX::XMStoreFloat3(&start, segment_start);
	DirectX::XMStoreFloat3(&end, segment_end);
	p_collider_renderer->RegisterCapsule(start, end, Collider.GetRadius(), Color);
}
#endif

// 相手の現在の攻撃を受けたか確認する.
bool Character::HasAcceptedHitFromCurrentAttack(const Character& Attacker) const noexcept
{
	if (!Attacker.m_AttackCollider.IsActive()) { return false; }

	const std::uint32_t activation_id = Attacker.m_AttackCollider.GetActivationId();
	for (const AcceptedAttack& accepted : m_AcceptedAttacks)
	{
		if (accepted.SourceCollider == &Attacker.m_AttackCollider && accepted.ActivationId == activation_id) { return true; }
	}
	return false;
}

// 衝突イベントから被弾を処理する.
void Character::ProcessHits()
{
	m_AcceptedAttacks.clear();
	// 被弾判定が無効な間は前フレームのイベントも適用しない.
	if (!m_DamageCollider.IsActive()) { return; }

	const auto& events = m_DamageCollider.GetCollisionEvents();
	for (size_t index = 0; index < events.size(); ++index)
	{
		const CollisionInfo& info = events[index];
		if (!info.IsHit) { continue; }

		// 同一スイング(相手攻撃コライダーの同一有効化)中の再ヒットは無視する
		// (重なっているフレームの間ダメージが毎フレーム入ることを防ぐ).
		if (!info.OtherCollider) { continue; }
		const ColliderBase* source = info.OtherCollider->GetAttackSource();
		const auto it = m_ProcessedAttackIds.find(source);
		if (it != m_ProcessedAttackIds.end() && it->second >= info.AttackActivationId) { continue; }
		bool duplicate = false;
		for (size_t earlier = 0; earlier < index; ++earlier)
		{
			const CollisionInfo& previous = events[earlier];
			if (previous.IsHit && previous.OtherCollider && previous.OtherCollider->GetAttackSource() == source &&
				previous.AttackActivationId == info.AttackActivationId) { duplicate = true; break; }
		}
		if (duplicate) { continue; }

		// 無視した攻撃も、末尾で履歴へ残す.
		if (ShouldIgnoreHit(info)) { continue; }

		HitEvent hit_event{};
		hit_event.AttackAmount = info.AttackAmount;
		hit_event.ContactPoint = info.ContactPoint;
		hit_event.Normal       = info.Normal;
		hit_event.AttackOrigin = source->GetOwnerPosition();

		ApplyDamage(hit_event);

		m_AcceptedAttacks.push_back({ source, info.AttackActivationId });

		NotifyAcceptedHit(hit_event);
	}
	for (const CollisionInfo& info : events)
	{
		if (!info.IsHit || !info.OtherCollider) { continue; }
		std::uint32_t& accepted = m_ProcessedAttackIds[info.OtherCollider->GetAttackSource()];
		accepted = (std::max)(accepted, info.AttackActivationId);
	}
}

// 被弾成立時のヒットストップと演出を通知する.
void Character::NotifyAcceptedHit(const HitEvent& Event)
{
	// ヒットストップ(命中演出. ほぼ停止に近いスケールを一瞬だけ. Player/Boss対称).
	GameTime::SetTimeScale(CombatTuning::Get().HitStopScale, CombatTuning::Get().HitStopDuration);

	// Combat基礎SEイベント(EventBus経由の疎結合配信. パリィ済み攻撃は上で除外済みのため発火しない).
	// Player被弾だけは専用SEを当てる(読み合いの勝ち/負けを音で判別できるようにするため).
	if (EventBus* p_event_bus = ServiceLocator::Get<EventBus>())
	{
		const bool victim_is_player = (m_DamageCollider.GetMyMask() & eCollisionGroup::PlayerDamage) != eCollisionGroup::None;
		if (victim_is_player)
		{
			p_event_bus->Publish(PlayerDamagedEvent{ this, Event.ContactPoint });
		}
		else
		{
			p_event_bus->Publish(CombatHitEvent{ this, Event.ContactPoint });

			// プレイヤー以外の被弾は、接触点にダメージ数値を表示する.
			const int damage = DamageForPopup(Event.AttackAmount);
			p_event_bus->Publish(DamagePopupEvent{ damage, 0.0f, 0.0f, Event.ContactPoint, true });
		}
	}
}

// 実体判定の押し出しを処理する.
void Character::ProcessBodyCollisions()
{
	if (!m_BodyCollider.IsActive()) { return; }

	// 押し出し専用の実体判定. 固定物や咆哮に対してはめり込みを全量戻す.
	// (NormalはSelfCollider→OtherCollider方向のため、自分は法線の逆方向へ移動する).
	for (const CollisionInfo& info : m_BodyCollider.GetCollisionEvents())
	{
		if (!info.IsHit) { continue; }
		// 再有効化する前の接触では押し出さない.
		if (info.SelfActivationId != m_BodyCollider.GetActivationId()) { continue; }

		const bool is_fixed_body = info.OtherCollider != nullptr &&
			(info.OtherCollider->GetMyMask() & (eCollisionGroup::StaticGeometry | eCollisionGroup::BossPush)) != eCollisionGroup::None;
		const float push = is_fixed_body ? info.PenetrationDepth : info.PenetrationDepth * 0.5f;

		// 水平成分のみ押し出す(Y押し出しは地面コライダーが無い現状では沈み込み・浮きの原因になるため).
		AddPosition({ -info.Normal.x * push, 0.0f, -info.Normal.z * push });
	}
}

// ワールド座標指定のエフェクト再生(パーティクルシステムへ接続. 現在はヒットエフェクトのみ).
void Character::PlayEffectAtWorldPos(const std::string& Name, const DirectX::XMFLOAT3& WorldPos, float Scale, bool IsUI)
{
	(void)Name; (void)Scale; (void)IsUI; // v1は名前・スケール未対応の固定ヒットエフェクト.

	if (ParticleSystem* p_particle_system = ServiceLocator::Get<ParticleSystem>()) {
		p_particle_system->SpawnHitEffect(WorldPos);
	}
}
