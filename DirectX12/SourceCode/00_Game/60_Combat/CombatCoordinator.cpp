#include "CombatCoordinator.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>
#include <windows.h>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/50_Keyframe/KeyframeCamera.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/60_Combat/CombatEvents.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "10_Ggraphic/20_Render/PostProcess/PostProcessPipeline.h"
#include "99_Utility/Event/EventBus.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	constexpr float PARRY_REACTION_DISTANCE = 2.5f;  // パリィ成立後、PlayerがBossの正面に収まる距離.
	constexpr float PARRY_REACTION_DURATION = 0.35f; // 位置合わせにかける時間(秒).

	// 通常カメラの方位を保ち、打ち合う瞬間だけ低く構える.
	constexpr float PARRY_CAMERA_FOV_RAD       = DirectX::XMConvertToRadians(35.0f);
	constexpr float PARRY_CAMERA_ENTRY_DURATION = 0.035f;
	constexpr float PARRY_CAMERA_HOLD_DURATION = 0.08f;
	constexpr float PARRY_CAMERA_RETURN_DURATION = 0.065f;

	constexpr float PARRY_CAMERA_FIT_RADIUS_MARGIN = 1.15f; // 腕・剣先は実体球に収まらない分を余裕で補う.

	// 構図用の球が有限の中心と正の半径を持つか.
	bool IsValidFramingSphere(const DirectX::XMFLOAT4& Sphere) noexcept
	{
		return std::isfinite(Sphere.x) && std::isfinite(Sphere.y) && std::isfinite(Sphere.z)
			&& std::isfinite(Sphere.w) && Sphere.w > 0.0f;
	}

	/**********************************************************
	* @brief     : 2つの球を含む球を求める.
	* @param[in] : A      1つ目の球.
	* @param[in] : B      2つ目の球.
	* @param[out]: Result 2つの球を含む球.
	* @return    : bool   球を求められたらtrue.
	**********************************************************/
	bool MergeFramingSpheres(const DirectX::XMFLOAT4& A, const DirectX::XMFLOAT4& B, DirectX::XMFLOAT4& Result) noexcept
	{
		if (!IsValidFramingSphere(A) || !IsValidFramingSphere(B)) { return false; }

		const float dx = B.x - A.x;
		const float dy = B.y - A.y;
		const float dz = B.z - A.z;
		const float center_distance = std::sqrtf(dx * dx + dy * dy + dz * dz);
		if (!std::isfinite(center_distance)) { return false; }

		if (center_distance == 0.0f) {
			Result = (A.w >= B.w) ? A : B;
			return true;
		}

		if (center_distance + B.w <= A.w) { Result = A; return true; }
		if (center_distance + A.w <= B.w) { Result = B; return true; }

		const float merged_radius = (center_distance + A.w + B.w) * 0.5f;
		const float t = (merged_radius - A.w) / center_distance;
		Result = {
			A.x + dx * t,
			A.y + dy * t,
			A.z + dz * t,
			merged_radius
		};
		return IsValidFramingSphere(Result);
	}

	/**********************************************************
	* @brief     : 移動前後のPlayerとBossを含む球を求める.
	* @param[in] : BossSphere           Bossの実体球.
	* @param[in] : PlayerSphere         Playerの実体球.
	* @param[in] : PlayerPosition       Playerの現在位置.
	* @param[in] : PlayerTargetPosition Playerの移動先.
	* @param[out]: Result               両者を含む球.
	* @return    : bool                 球を求められたらtrue.
	**********************************************************/
	bool BuildParryFramingBounds(const DirectX::XMFLOAT4& BossSphere, const DirectX::XMFLOAT4& PlayerSphere,
		const DirectX::XMFLOAT3& PlayerPosition, const DirectX::XMFLOAT3& PlayerTargetPosition, DirectX::XMFLOAT4& Result) noexcept
	{
		DirectX::XMFLOAT4 shifted_player = PlayerSphere;
		shifted_player.x += PlayerTargetPosition.x - PlayerPosition.x;
		shifted_player.y += PlayerTargetPosition.y - PlayerPosition.y;
		shifted_player.z += PlayerTargetPosition.z - PlayerPosition.z;
		if (!IsValidFramingSphere(shifted_player)) { return false; }

		if (!MergeFramingSpheres(BossSphere, PlayerSphere, Result)) { return false; }
		return MergeFramingSpheres(Result, shifted_player, Result);
	}

	// 投影行列から画面の縦横比を取得.
	float ReadCameraAspect(const CameraBase& Camera) noexcept
	{
		DirectX::XMFLOAT4X4 projection{};
		DirectX::XMStoreFloat4x4(&projection, Camera.GetProjMatrix());

		const float p11 = projection._11;
		const float p22 = projection._22;
		if (!std::isfinite(p11) || !std::isfinite(p22) || p11 <= 0.0f || p22 <= 0.0f) { return 0.0f; }

		const float aspect = p22 / p11;
		return (std::isfinite(aspect) && aspect > 0.0f) ? aspect : 0.0f;
	}

	/**********************************************************
	* @brief     : 球全体が画角に収まる視点と注視点の距離を求める.
	* @param[in] : Bounds      構図に収める球.
	* @param[in] : Aspect      画面の縦横比.
	* @param[out]: OutDistance 視点と注視点の距離.
	* @param[in] : FovY        縦方向の画角(ラジアン).
	* @return    : bool        距離を求められたらtrue.
	**********************************************************/
	// 縦横の狭い方の半角で合わせる.
	bool ComputeParryFitDistance(const DirectX::XMFLOAT4& Bounds, float Aspect, float& OutDistance,
		float FovY = PARRY_CAMERA_FOV_RAD) noexcept
	{
		if (!IsValidFramingSphere(Bounds) || !std::isfinite(Aspect) || Aspect <= 0.0f ||
			!std::isfinite(FovY) || FovY <= 0.0f || FovY >= DirectX::XM_PI) { return false; }

		const float margin_radius = Bounds.w * PARRY_CAMERA_FIT_RADIUS_MARGIN;
		const float vertical_half = FovY * 0.5f;
		const float horizontal_half = std::atanf(std::tanf(vertical_half) * Aspect);
		const float effective_half = (horizontal_half < vertical_half) ? horizontal_half : vertical_half;
		const float sin_half = std::sinf(effective_half);
		if (!std::isfinite(sin_half) || sin_half <= 0.0001f) { return false; }

		const float distance = margin_radius / sin_half;
		if (!std::isfinite(distance) || distance <= 0.0f) { return false; }

		OutDistance = distance;
		return true;
	}

	// 構図の距離調整が有効か.
	bool IsCameraFitEnabled() noexcept
	{
		char value[2] = {};
		const DWORD length = ::GetEnvironmentVariableA("SENZAN_PARRY_CAMERA_FIT_COMPARE", value, sizeof(value));
		return length == 0 || (length == 1 && value[0] == '1');
	}

	// パリィ専用カメラに揺れを加える.
	void ApplyParryCameraShake(CameraManager& Cameras, float PlayerScale) noexcept
	{
		const float scale = std::fabs(PlayerScale);
		if (!std::isfinite(scale) || scale <= 0.0f || Cameras.GetActiveName() != "ParryReaction") { return; }
		if (CameraBase* p_camera = Cameras.GetActive()) {
			p_camera->ShakeIndependent(0.12f * scale / 3.0f, 0.12f);
		}
	}
}

// 戦闘演出の対象を設定.
void CombatCoordinator::Initialize(const PlayerCombatView& PlayerView, const BossCombatView& BossView) noexcept
{
	m_PlayerView = PlayerView;
	m_BossView   = BossView;
}

// シーン終了時に参照を解除.
void CombatCoordinator::Clear() noexcept
{
	m_PlayerView.reset();
	m_BossView.reset();
}

// パリィ成立時の演出を開始.
void CombatCoordinator::OnParrySuccess()
{
	BeginParryReaction(false);
}

// 実測した刀の接触から演出を開始.
void CombatCoordinator::OnSwordParrySuccess(const SwordParryImpact& Impact)
{
	BeginParryReaction(false, &Impact);
}

// 飛び道具のパリィ成立時の演出を開始.
void CombatCoordinator::OnProjectileParrySuccess()
{
	BeginParryReaction(true);
}

// パリィ成立時の反応を設定.
void CombatCoordinator::BeginParryReaction(bool PreservePlayerPosition, const SwordParryImpact* pImpact)
{
	// パリィ成功SEイベント(EventBus経由. 成立そのものの通知のためView未接続でも発火させる).
	if (EventBus* p_event_bus = ServiceLocator::Get<EventBus>()) {
		p_event_bus->Publish(ParrySuccessEvent{ pImpact ? std::optional{ *pImpact } : std::nullopt });
	}

	if (!m_PlayerView || !m_BossView) { return; }

	// 刀が触れる演出では武器の色と通常カメラを保つ.
	if (!pImpact) {
		if (PostProcessPipeline* p_post_process = ServiceLocator::Get<PostProcessPipeline>()) {
			p_post_process->StartParryCircle();
		}
	}

	// パリィ成立スローモーション(グローバル時間スケール. 専用カメラ演出も自動的にスローで進む).
	if (pImpact) {
		// 押し合いにスローを集中させ、解放と反撃はすぐに速度を戻す.
		constexpr float CLASH_TIME_SCALE{ 0.55f };
		constexpr float CLASH_SLOW_SECONDS{ SwordParryImpact::CLASH_HOLD_SECONDS + 0.025f };
		GameTime::SetTimeScale(CLASH_TIME_SCALE, CLASH_SLOW_SECONDS);
	}
	else { GameTime::SetTimeScale(CombatTuning::Get().ParrySlowScale, CombatTuning::Get().ParrySlowDuration); }

	const DirectX::XMFLOAT3 player_pos = m_PlayerView->GetPosition();
	const DirectX::XMFLOAT3 boss_pos   = m_BossView->GetPosition();

	const float dx = player_pos.x - boss_pos.x;
	const float dz = player_pos.z - boss_pos.z;
	const float distance = std::sqrtf(dx * dx + dz * dz);

	// Bossから見たPlayer方向の単位ベクトル(水平距離がほぼ0の異常値だけ前方固定で回避する).
	const float nx = (distance > 0.0001f) ? dx / distance : 0.0f;
	const float nz = (distance > 0.0001f) ? dz / distance : 1.0f;

	// Bossとの間合いを合わせる(飛び道具の場合は位置を維持).
	const bool stay_in_place{ PreservePlayerPosition || pImpact != nullptr };
	const DirectX::XMFLOAT3 player_target_pos = {
		stay_in_place ? player_pos.x : boss_pos.x + nx * PARRY_REACTION_DISTANCE,
		player_pos.y,
		stay_in_place ? player_pos.z : boss_pos.z + nz * PARRY_REACTION_DISTANCE
	};

	// atan2f(x, z): 0度 = +Z軸方向(前方)を正面とする(AngleToTargetDeg系と同じ規約).
	const float boss_to_player_yaw_deg = std::atan2f(nx, nz) * (180.0f / DirectX::XM_PI);
	const float player_to_boss_yaw_deg = std::atan2f(-nx, -nz) * (180.0f / DirectX::XM_PI);

	// Playerの位置合わせ後もBossの硬直を残す.
	const float boss_stagger_duration = PARRY_REACTION_DURATION + CombatTuning::Get().ParryStaggerExtraDuration;

	m_BossView->EnterParryReaction(boss_pos, boss_to_player_yaw_deg, boss_stagger_duration, PreservePlayerPosition, pImpact);
	m_PlayerView->EnterParryReaction(player_target_pos, player_to_boss_yaw_deg, PARRY_REACTION_DURATION);
	if (pImpact) {
		// 接触した瞬間だけ通常カメラに短い衝撃を加える.
		constexpr float CLASH_SHAKE_INTENSITY{ 0.046f };
		constexpr float CLASH_SHAKE_SECONDS{ 0.035f }; // 0.55倍スロー中は約64ms.
		if (auto* p_cameras = ServiceLocator::Get<CameraManager>()) {
			if (auto* p_camera = p_cameras->GetActive()) {
				p_camera->ShakeIndependent(CLASH_SHAKE_INTENSITY, CLASH_SHAKE_SECONDS);
			}
		}
		return;
	}

	// 元の画角を保ち、両者が入る低いカメラへ切り替える.
	if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
		CameraBase* p_active_camera = p_camera_manager->GetActive();
		if (!p_active_camera || p_camera_manager->GetActiveName() == "ParryReaction") { return; }
		const DirectX::XMFLOAT3 entry_eye = p_active_camera->GetPosition();
		const DirectX::XMFLOAT3 entry_look = p_active_camera->GetLook();
		const float fov = p_active_camera->GetFovY();
		const float aspect = ReadCameraAspect(*p_active_camera);
		DirectX::XMFLOAT3 forward{}, right{};
		p_active_camera->GetMovementBasis(forward, right);
		const float horizontal_length = std::hypot(forward.x, forward.z);
		if (!std::isfinite(horizontal_length) || horizontal_length < 0.0001f ||
			!std::isfinite(fov) || fov <= 0.0f || fov >= DirectX::XM_PI || aspect <= 0.0f) { return; }

		DirectX::XMFLOAT4 framing_bounds{};
		if (!BuildParryFramingBounds(m_BossView->GetBodyFramingSphere(), m_PlayerView->GetBodyFramingSphere(),
			player_pos, player_target_pos, framing_bounds)) { return; }
		const DirectX::XMFLOAT3 shot_look_at{ framing_bounds.x, framing_bounds.y, framing_bounds.z };
		const float scale = std::fabs(m_PlayerView->GetPresentationScaleY());
		if (!std::isfinite(scale) || scale <= 0.0f) { return; }
		const float eye_height = (std::max)(player_pos.y, boss_pos.y) + 0.55f * scale;
		const float dy = eye_height - shot_look_at.y;
		float fit_distance = 0.0f;
		if (IsCameraFitEnabled() && !ComputeParryFitDistance(framing_bounds, aspect, fit_distance, fov)) { return; }
		const float entry_distance = std::hypot(entry_eye.x - shot_look_at.x, entry_eye.z - shot_look_at.z);
		const float fit_horizontal = std::sqrtf((std::max)(0.0f, fit_distance * fit_distance - dy * dy));
		const float horizontal_distance = (std::max)(entry_distance, (std::max)(fit_horizontal, 2.0f * scale));
		const DirectX::XMFLOAT3 low_eye{
			shot_look_at.x - forward.x / horizontal_length * horizontal_distance,
			eye_height,
			shot_look_at.z - forward.z / horizontal_length * horizontal_distance };

		// 最初と最後を元の構図に揃え、側面へのカットと復帰時の反転を避ける.
		std::vector<CameraKeyframe> keyframes = {
			{ entry_eye, entry_look, fov, 0.0f, MyEasing::Type::Liner },
			{ low_eye, shot_look_at, fov, PARRY_CAMERA_ENTRY_DURATION, MyEasing::Type::OutCubic },
			{ low_eye, shot_look_at, fov, PARRY_CAMERA_HOLD_DURATION, MyEasing::Type::Liner },
			{ entry_eye, entry_look, fov, PARRY_CAMERA_RETURN_DURATION, MyEasing::Type::InOutCubic },
		};
		p_camera_manager->PlayOneShot("ParryReaction", std::move(keyframes));
		if (CameraBase* p_shot_camera = p_camera_manager->GetActive()) {
			p_shot_camera->SetAspect(aspect);
			p_shot_camera->UpdateViewProjection();
		}
		ApplyParryCameraShake(*p_camera_manager, m_PlayerView->GetPresentationScaleY());
	}
}
