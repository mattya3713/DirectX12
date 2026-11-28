#include "Parry.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <DirectXMath.h>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "00_Game/60_Combat/CombatCoordinator.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "00_Game/60_Combat/SwordParryImpact.h"
#include "10_Ggraphic/20_Render/Particle/ParticleSystem.h"
#include "99_Utility/DirectXMath/DirectXMathExpansion.h"
#include "99_Utility/Math/Easing/Easing.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	constexpr float PARRY_REACTION_ROTATE_SPEED = 720.0f; // リアクション中の向き直り速度(度/秒).
	constexpr float PARRY_HOLD_SECONDS = 1.12f;
	constexpr float PARRY_SUCCESS_SECONDS = 0.6f;
	constexpr float SWORD_PARRY_RECOVERY_SECONDS{ 0.40f }; // 弾き始めから待機に戻るまでの時間.
	constexpr float PARRY_SUCCESS_SPEED = 2.3f;
	constexpr float PARRY_RELEASE_START_SECONDS = 2.926f;
	constexpr float PARRY_RELEASE_SECONDS = 1.0f / 60.0f; // 旧60FPSの離脱1フレームを基準にする.

	/**********************************************************
	* @brief     : パリィ成立位置へ斬撃パーティクルを生成する.
	* @param[in] : Particles 描画先のパーティクルシステム.
	* @param[in] : Player_   パリィしたプレイヤー.
	* @param[in] : Info      攻撃との接触情報.
	**********************************************************/
	void SpawnParrySlashParticles(ParticleSystem& Particles, Player& Player_, const CollisionInfo& Info)
	{
		const DirectX::XMFLOAT4 body_sphere = Player_.GetBodyFramingSphere();
		DirectX::XMFLOAT3 center = Info.ContactPoint;
		// 近似接点が体内へ埋まるため、上半身のカメラ側へ寄せる.
		center.y = (std::max)(center.y, body_sphere.y + body_sphere.w * 0.5f);
		const DirectX::XMFLOAT3& rotation = Player_.GetTransform().Rotation;
		const DirectX::XMMATRIX rotation_matrix = DirectX::XMMatrixRotationRollPitchYawFromVector(DirectX::XMLoadFloat3(&rotation));
		DirectX::XMFLOAT3 normal{};
		DirectX::XMStoreFloat3(&normal, DirectX::XMVector3TransformNormal(
			DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rotation_matrix));
		if (const CameraManager* cp_cameras = ServiceLocator::Get<CameraManager>()) {
			if (const CameraBase* cp_camera = cp_cameras->GetActive()) {
				const DirectX::XMFLOAT3& camera_pos = cp_camera->GetPosition();
				const DirectX::XMFLOAT3 to_camera{ camera_pos.x - center.x, camera_pos.y - center.y, camera_pos.z - center.z };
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
			Particles.SpawnSlash(center, normal, roll, radius, width, { 1.0f, 0.92f, 0.7f, 1.0f }, 0.12f);
		}
	}
}

namespace PlayerState {

// 初期化.
Parry::Parry(Player* pOwner) noexcept
	: Combat				( pOwner )
	, m_ElapsedTime			{ 0.0f }
	, m_ClipDuration			{ 0.0f }
	, m_IsReleasing			{ false }
	, m_ReleaseElapsed		{ 0.0f }
	, m_IsReacting			{ false }
	, m_IsCounterQueued		{ false }
	, m_ReactionElapsedTime	{ 0.0f }
	, m_ReactionStartPos		{}
{
}

// 構えとパリィ判定の準備.
void Parry::Enter()
{
	Combat::Enter();

	m_ElapsedTime = 0.0f;
	m_IsReacting  = false;
	m_IsCounterQueued = false;
	m_IsReleasing = false;
	m_ReleaseElapsed = 0.0f;
	GetPlayer()->SetMoveVec({}, PlayerAccess::MovementKey{});
	// 構え中も被弾する. 成立した攻撃だけダメージを無視.
	GetPlayer()->SetParryColliderActive(true);
	GetPlayer()->SetSwordParryEnd(1.0f);
	GetPlayer()->ClearSwordParryContact();

	// 元モーションを手動再生し、構えの先頭から始める.
	ApplyNamedClip("player_parry");
	GetPlayer()->SetAnimationLooping(false);
	GetPlayer()->SetAnimPlaybackSpeed(0.0f);
	GetPlayer()->SetCurrentFrame(0.0f);
	m_ClipDuration = GetPlayer()->GetCurrentAnimationDurationSeconds();
	if (!std::isfinite(m_ClipDuration) || m_ClipDuration < PARRY_RELEASE_START_SECONDS + PARRY_RELEASE_SECONDS) {
		throw std::runtime_error("Native player parry clip unavailable.");
	}
}

// 入力とパリィ成立後の切り返しを更新.
void Parry::Update()
{
	// 必殺技・回避の入力を優先.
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
	// スロー中も構えと切り返しは実時間で進める.
	const float delta_time = GameTime::GetUnscaledDeltaTime();
	if (!std::isfinite(delta_time) || delta_time < 0.0f) { return; }
	Combat::Update();

	// 接触した攻撃のパリィ成立を通知.
	if (!GetPlayer()->HasParryReactionTarget())
	{
		for (const CollisionInfo& info : GetPlayer()->GetParryCollisionEvents())
		{
			if (!info.IsHit) { continue; }

			// 同じ攻撃が被弾判定へ触れてもダメージを受けないよう記録.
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
						SpawnParrySlashParticles(*p_particles, *GetPlayer(), info);
					}
				}
			}
			break; // 1フレームに1回で十分.
		}
	}

	// 成功後は目標位置へ合わせて切り返す.
	if (GetPlayer()->HasParryReactionTarget())
	{
		if (!m_IsReacting)
		{
			m_IsReacting          = true;
			m_ReactionElapsedTime = 0.0f;
			m_ReactionStartPos    = GetPlayer()->GetPosition();
		}

		m_ReactionElapsedTime += delta_time;
		const float contact_time{ GetPlayer()->GetSwordParryContactSeconds() };
		const bool sword_contact{ contact_time >= 0.0f };
		const float release{ sword_contact ?
			(std::max)(0.0f, m_ReactionElapsedTime - SwordParryImpact::CLASH_HOLD_SECONDS) : m_ReactionElapsedTime };
		// 刀が噛み合っている間の押下は保持し、弾きが進んだら一段目へ渡す.
		if (sword_contact) {
			if (const auto* p_pad = ServiceLocator::Get<VirtualPad>();
				p_pad && p_pad->IsActionDown(VirtualPad::eGameAction::Attack)) { m_IsCounterQueued = true; }
			if (m_IsCounterQueued && release >= 0.10f) {
				GetPlayer()->ChangeState(PlayerState::eID::AttackCombo_0);
				return;
			}
		}
		// 接点を保って腕と体で受け止め、押し込んだ姿勢を弾くまで残す.
		constexpr float BRACE_CLIP_ADVANCE{ 0.06f };
		const float brace_elapsed{ m_ReactionElapsedTime - SwordParryImpact::IMPACT_STOP_SECONDS };
		const float brace_time{ std::clamp(brace_elapsed / SwordParryImpact::BRACE_SECONDS, 0.0f, 1.0f) };
		const float brace{ sword_contact ? BRACE_CLIP_ADVANCE * brace_time * brace_time * (3.0f - 2.0f * brace_time) : 0.0f };
		const float animation_time{ (sword_contact ? contact_time : PARRY_HOLD_SECONDS) + brace +
			PARRY_SUCCESS_SPEED * (std::min)(release, PARRY_SUCCESS_SECONDS) };
		GetPlayer()->SetCurrentFrame((std::min)(animation_time, m_ClipDuration) * 30.0f);

		const float duration      = GetPlayer()->GetParryReactionDuration();
		const float clamped_time  = std::min(m_ReactionElapsedTime, duration);

		DirectX::XMFLOAT3 position = {};
		MyEasing::UpdateEasing(MyEasing::Type::OutCubic, clamped_time, duration,
			m_ReactionStartPos, GetPlayer()->GetParryReactionTargetPos(), position);
		GetPlayer()->SetPosition(position);
		if (!sword_contact || release > 0.0f) {
			GetPlayer()->RotateToTarget(GetPlayer()->GetParryReactionTargetYawDeg(), PARRY_REACTION_ROTATE_SPEED);
		}

		if (release >= (sword_contact ? SWORD_PARRY_RECOVERY_SECONDS : PARRY_SUCCESS_SECONDS))
		{
			GetPlayer()->ClearParryReactionTarget();
			m_IsReacting = false;
			GetPlayer()->ChangeState(PlayerState::eID::Idle);
		}
		return; // リアクション中は下の通常タイムアウト判定を行わない.
	}

	// 解除モーションが終わったら待機へ戻る.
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

	// 受付終了をまたぐ更新は、その時刻までだけ刀を受け付ける.
	const float wait{ CombatTuning::Get().ParryMaxWaitTime };
	if (delta_time > 0.0f && m_ElapsedTime < wait) {
		GetPlayer()->SetSwordParryEnd(std::clamp((wait - m_ElapsedTime) / delta_time, 0.0f, 1.0f));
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

// パリィ判定と切り返しを解除.
void Parry::Exit()
{
	GetPlayer()->SetParryColliderActive(false);
	GetPlayer()->SetSwordParryEnd(-1.0f);
	GetPlayer()->ClearSwordParryContact();

	// 途中で抜けても、次の構えへ切り返しを持ち越さない.
	GetPlayer()->ClearParryReactionTarget();
	m_IsReacting = false;

	GetPlayer()->SetDamageColliderActive(true);

	Combat::Exit();
}

} // namespace PlayerState
