#include "Parry.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/60_Combat/CombatCoordinator.h"
#include "00_Game/00_GameLoop/Time/Time.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "10_Ggraphic/20_Render/Particle/ParticleSystem.h"
#include "99_Utility/DirectXMath/DirectXMathExpansion.h"
#include "99_Utility/Math/Easing/Easing.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	constexpr float PARRY_REACTION_ROTATE_SPEED = 720.0f; // リアクション中の向き直り速度(度/秒).
	constexpr float PARRY_HOLD_SECONDS = 1.12f;
	constexpr float PARRY_SUCCESS_SECONDS = 0.6f;
	constexpr float PARRY_SUCCESS_SPEED = 2.3f;
	constexpr float PARRY_RELEASE_START_SECONDS = 2.926f;
	constexpr float PARRY_RELEASE_SECONDS = 1.0f / 60.0f; // 旧60FPSの離脱1フレームを基準にする.
}

namespace PlayerState {

Parry::Parry(Player* pOwner) noexcept
	: Combat(pOwner)
{
}

void Parry::Enter()
{
	Combat::Enter();

	m_ElapsedTime = 0.0f;
	m_IsReacting  = false;
	m_IsReleasing = false;
	m_ReleaseElapsed = 0.0f;
	GetPlayer()->SetMoveVec({}, PlayerAccess::MovementKey{});
	// パリィはリスクのある一発勝負(Sekiro型)のため、構え中も被弾判定は有効のまま
	// (SetDamageColliderActive(false)は呼ばない. 成立した攻撃のみProcessHits側で無視する).
	GetPlayer()->SetParryColliderActive(true); // パリィ判定を有効化.

	ApplyNamedClip("player_parry");
	GetPlayer()->SetAnimationLooping(false);
	GetPlayer()->SetAnimPlaybackSpeed(0.0f);
	GetPlayer()->SetCurrentFrame(0.0f);
	m_ClipDuration = GetPlayer()->GetCurrentAnimationDurationSeconds();
	if (!std::isfinite(m_ClipDuration) || m_ClipDuration < PARRY_RELEASE_START_SECONDS + PARRY_RELEASE_SECONDS) {
		throw std::runtime_error("Native player parry clip unavailable.");
	}
}

void Parry::Update()
{
	if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>())
	{
		if ((p_pad->IsActionDown(VirtualPad::eGameAction::SpecialAttack) ||
			p_pad->IsActionPress(VirtualPad::eGameAction::SpecialAttack)) &&
			GetPlayer()->GetCurrentUltValue() >= GetPlayer()->GetMaxUltValue()) {
			GetPlayer()->ChangeState(PlayerState::eID::SpecialMove);
			return;
		}
		if (p_pad->IsActionDown(VirtualPad::eGameAction::Dodge)) {
			GetPlayer()->ChangeState(PlayerState::eID::DodgeExecute);
			return;
		}
	}
	const float delta_time = GameTime::GetUnscaledDeltaTime();
	if (!std::isfinite(delta_time) || delta_time < 0.0f) { return; }
	Combat::Update();

	// パリィ判定コライダーがEnemyAttackを検出したら成立とみなし、CombatCoordinatorへ通知する
	// (この呼び出しでPlayer::HasParryReactionTarget()がtrueになり、下のリアクション処理へ入る).
	if (!GetPlayer()->HasParryReactionTarget())
	{
		for (const CollisionInfo& info : GetPlayer()->GetParryCollisionEvents())
		{
			if (!info.IsHit) { continue; }

			// 成立した攻撃の有効化IDを記録し、同一攻撃のダメージ適用を防ぐ
			// (パリィ構え中も被弾判定が有効なため、同じ攻撃がDamageColliderにも検出されうる).
			GetPlayer()->NotifyParriedAttack(info.AttackActivationId, info.OtherCollider);

			bool projectile = false;
			if (Boss* p_boss = ServiceLocator::Get<Boss>()) { projectile = p_boss->TryReflectSnowball(info.OtherCollider); }
			if (CombatCoordinator* p_coordinator = ServiceLocator::Get<CombatCoordinator>())
			{
				if (projectile) { p_coordinator->OnProjectileParrySuccess(); }
				else { p_coordinator->OnParrySuccess(); }
				if (GetPlayer()->HasParryReactionTarget()) {
					GetPlayer()->AddUltValue(100.0f * GetPlayer()->ComboMultiplier(), PlayerAccess::ComboEconomyKey{});
					if (ParticleSystem* p_particles = ServiceLocator::Get<ParticleSystem>()) {
						const DirectX::XMFLOAT4 body_sphere = GetPlayer()->GetBodyFramingSphere();
						DirectX::XMFLOAT3 center = info.ContactPoint;
						// 近似接点が体内へ埋まるため、上半身のカメラ側へ寄せる.
						center.y = (std::max)(center.y, body_sphere.y + body_sphere.w * 0.5f);
						const DirectX::XMFLOAT3& rotation = GetPlayer()->GetTransform().Rotation;
						const DirectX::XMMATRIX rotation_matrix = DirectX::XMMatrixRotationRollPitchYawFromVector(DirectX::XMLoadFloat3(&rotation));
						DirectX::XMFLOAT3 normal{};
						DirectX::XMStoreFloat3(&normal, DirectX::XMVector3TransformNormal(
							DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rotation_matrix));
						if (const CameraManager* p_cameras = ServiceLocator::Get<CameraManager>()) {
							if (const CameraBase* p_camera = p_cameras->GetActive()) {
								const DirectX::XMFLOAT3& camera_pos = p_camera->GetPosition();
								const DirectX::XMFLOAT3 to_camera{
									camera_pos.x - center.x, camera_pos.y - center.y, camera_pos.z - center.z };
								const float length_sq = to_camera.x * to_camera.x + to_camera.y * to_camera.y + to_camera.z * to_camera.z;
								if (std::isfinite(to_camera.x) && std::isfinite(to_camera.y) && std::isfinite(to_camera.z) &&
									std::isfinite(length_sq) && length_sq > 1e-6f) {
									const float inv_length = 1.0f / std::sqrt(length_sq);
									normal = { to_camera.x * inv_length, to_camera.y * inv_length, to_camera.z * inv_length };
								}
							}
						}
						const float surface_offset = body_sphere.w * 0.5f;
						center.x += normal.x * surface_offset;
						center.y += normal.y * surface_offset;
						center.z += normal.z * surface_offset;
						const float radius = body_sphere.w * 0.25f;
						const float width = radius * 0.15f;
						const float rolls[] = { 0.0f, DirectX::XM_PI / 3.0f, -DirectX::XM_PI / 3.0f };
						for (const float roll : rolls) {
							p_particles->SpawnSlash(center, normal, roll, radius, width, { 1.0f, 0.92f, 0.7f, 1.0f }, 0.12f);
						}
					}
				}
			}
			break; // 1フレームに1回で十分.
		}
	}

	// パリィ成立リアクション中(BossState::ParryReactionと対の処理. CombatCoordinator参照).
	if (GetPlayer()->HasParryReactionTarget())
	{
		if (!m_IsReacting)
		{
			m_IsReacting          = true;
			m_ReactionElapsedTime = 0.0f;
			m_ReactionStartPos    = GetPlayer()->GetPosition();
		}

		m_ReactionElapsedTime += delta_time;
		const float animation_time = PARRY_HOLD_SECONDS + PARRY_SUCCESS_SPEED *
			(std::min)(m_ReactionElapsedTime, PARRY_SUCCESS_SECONDS);
		GetPlayer()->SetCurrentFrame((std::min)(animation_time, m_ClipDuration) * 30.0f);

		const float duration      = GetPlayer()->GetParryReactionDuration();
		const float clamped_time  = std::min(m_ReactionElapsedTime, duration);

		DirectX::XMFLOAT3 position = {};
		MyEasing::UpdateEasing(MyEasing::Type::OutCubic, clamped_time, duration,
			m_ReactionStartPos, GetPlayer()->GetParryReactionTargetPos(), position);
		GetPlayer()->SetPosition(position);
		GetPlayer()->RotateToTarget(GetPlayer()->GetParryReactionTargetYawDeg(), PARRY_REACTION_ROTATE_SPEED);

		if (m_ReactionElapsedTime >= PARRY_SUCCESS_SECONDS)
		{
			GetPlayer()->ClearParryReactionTarget();
			m_IsReacting = false;
			GetPlayer()->ChangeState(PlayerState::eID::Idle);
		}
		return; // リアクション中は下の通常タイムアウト判定を行わない.
	}

	if (m_IsReleasing)
	{
		m_ReleaseElapsed += delta_time;
		if (m_ReleaseElapsed >= PARRY_RELEASE_SECONDS) {
			GetPlayer()->ChangeState(PlayerState::eID::Idle);
			return;
		}
		GetPlayer()->SetCurrentFrame((std::min)(PARRY_RELEASE_START_SECONDS + m_ReleaseElapsed, m_ClipDuration) * 30.0f);
		return;
	}

	m_ElapsedTime += delta_time;
	GetPlayer()->SetCurrentFrame((std::min)(m_ElapsedTime, PARRY_HOLD_SECONDS) * 30.0f);
	if (m_ElapsedTime >= CombatTuning::Get().ParryMaxWaitTime)
	{
		m_IsReleasing = true;
		m_ReleaseElapsed = 0.0f;
		GetPlayer()->SetCurrentFrame(PARRY_RELEASE_START_SECONDS * 30.0f);
	}
}

void Parry::Exit()
{
	GetPlayer()->SetParryColliderActive(false);

	// リアクション未消化のまま抜けた場合に備え、次回の構えへ持ち越さないようクリアする.
	GetPlayer()->ClearParryReactionTarget();
	m_IsReacting = false;

	GetPlayer()->SetDamageColliderActive(true);

	Combat::Exit();
}

} // namespace PlayerState
