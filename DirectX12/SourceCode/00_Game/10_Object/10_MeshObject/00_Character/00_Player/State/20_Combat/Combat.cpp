#include "Combat.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "Constant.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/ActionTimelineSettings.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "99_Utility/FileManager/FileManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	// 上半身ブレンドの比較設定を読み込む.
	bool IsUpperBodyBlendEnabled()
	{
		static const bool enabled = [] {
			char value[8]{};
			const DWORD length = GetEnvironmentVariableA("SENZAN_COMBAT_UPPER_BODY_BLEND", value, sizeof(value));
			if (length == 0 || (length < sizeof(value) && std::strcmp(value, "1") == 0)) { return true; }
			if (length < sizeof(value) && std::strcmp(value, "0") == 0) { return false; }
			throw std::runtime_error("Invalid SENZAN_COMBAT_UPPER_BODY_BLEND");
		}();
		return enabled;
	}
}

namespace PlayerState {

// 初期化.
Combat::Combat(Player* pOwner) noexcept
	: PlayerStateBase					( pOwner )
	, m_MinComboTransTime				{ 0.0f }
	, m_ComboStartTime					{ 0.0f }
	, m_ComboEndTime					{ 1.0f }
	, m_CurrentTime						{ 0.0f }
	, m_PreviousTime					{ 0.0f }
	, m_TraceFrameDelta					{ 0.0f }
	, m_TraceFrameStart					{}
	, m_IsComboAccepted					{ false }
	, m_IsColliderWindowJustStarted		{ false }
	, m_ComboInputBuffer				{}
	, m_AnimationClip					{}
	, m_AnimationSpeed					{ 0.0f }
	, m_EntryBlend						{ -1.0f }
	, m_SwordConfig						{}
	, m_ColliderWindows					{}
	, m_RushDirection					{ 0.0f, 0.0f, 1.0f }
	, m_IsRushEnabled					{ false }
	, m_IsTargetRush					{ false }
	, m_RushTotalDistance				{ 0.0f }
	, m_RushAppliedDistance				{ 0.0f }
	, m_RushPhaseRatio					{ 1.0f }
	, m_HasRushDistanceOverride			{ false }
{
}

// 攻撃時計と入力を初期化.
void Combat::Enter()
{
	m_CurrentTime     = 0.0f;
	m_PreviousTime = 0.0f;
	m_TraceFrameDelta = 0.0f;
	m_TraceFrameStart = GetPlayer()->GetTransform();
	m_IsComboAccepted = false;
	m_IsColliderWindowJustStarted = false;
	m_AnimationClip.clear();
	m_AnimationSpeed = 0.0f;
	m_EntryBlend = -1.0f;
	m_SwordConfig = {};
	m_ComboInputBuffer.Clear();
	m_ColliderWindows.clear();
	m_IsRushEnabled   = false;
	m_IsTargetRush = false;
	m_HasRushDistanceOverride = false;

	// 攻撃中に使う突進距離と踏み込み区間を確定.
	const float rush = CombatTuning::Get().ComboRushDistance;
	m_RushTotalDistance = (std::isfinite(rush) && rush >= 0.0f) ? rush : 0.0f;
	const float ratio = CombatTuning::Get().ComboRushPhaseRatio;
	m_RushPhaseRatio = (std::isfinite(ratio)) ? std::clamp(ratio, 0.1f, 1.0f) : 1.0f;
	m_RushAppliedDistance = 0.0f;

	GetPlayer()->ResetPlayerSwordAdjustment();
	GetPlayer()->SetAttackColliderActive(false);

	LoadSettings();
	GetPlayer()->SetPlayerSwordAdjustment(
		m_SwordConfig.RightRadiusScale, m_SwordConfig.RightShift,
		m_SwordConfig.LeftRadiusScale, m_SwordConfig.LeftShift);
}

// 攻撃時計と判定区間を更新.
void Combat::Update()
{
	m_PreviousTime = m_CurrentTime;
	m_TraceFrameDelta = GameTime::GetDeltaTime();
	m_TraceFrameStart = GetPlayer()->GetTransform();
	GetPlayer()->ClearAttackTrace();
	if (HasConfiguredAttack())
	{
		const float playback_speed = GetPlayer()->GetAnimPlaybackSpeed();
		if (std::isfinite(playback_speed) && playback_speed > 0.0f)
		{
			// クリップ終端後も硬直時間を進める.
			m_CurrentTime += m_TraceFrameDelta * (playback_speed / m_AnimationSpeed);
		}
	}
	else
	{
		m_CurrentTime = GetPlayer()->GetCurrentAnimationSeconds();
	}
	ProcessColliderWindows();
}

// 入力と攻撃判定を解除.
void Combat::Exit()
{
	m_ComboInputBuffer.Clear();
	for (ColliderWindow& window : m_ColliderWindows)
	{
		window.IsAct = false;
		window.IsEnd = false;
	}

	GetPlayer()->SetAttackColliderActive(false);
	GetPlayer()->ResetPlayerSwordAdjustment();

	GetPlayer()->SetAnimPlaybackSpeed(1.0f); // 再生速度を等速へ戻す(次Stateへの持ち越し防止).
}

// 向きと踏み込みを反映して軌跡を登録.
void Combat::LateUpdate()
{
	// 向きを合わせてから移動し、移動後の剣の軌跡を使う.
	PlayerStateBase::LateUpdate();
	ProcessRushMovement();
	if (m_IsColliderWindowJustStarted) { QueueSwordTrace(); }
}

// 攻撃モーションの再生.
void Combat::ApplyNamedAttackClip(const char* ClipName) const
{
	float duration = -1.0f;
	if (IsUpperBodyBlendEnabled()) {
		const float speed = GetPlayer()->GetAnimPlaybackSpeed();
		const bool has_legacy_timing = HasConfiguredAttack();
		float first = INFINITY;
		bool valid = !m_ColliderWindows.empty() && std::isfinite(speed) && speed > 0.0f;
		for (const ColliderWindow& window : m_ColliderWindows) {
			if (!std::isfinite(window.Start) || window.Start < 0.0f) { valid = false; break; }
			first = std::min(first, window.Start);
		}
		if (valid) { duration = std::min(0.2f, first / (has_legacy_timing ? speed / m_AnimationSpeed : speed)); }
	}
	GetPlayer()->SetNextUpperBodyBlendDuration(duration);
	if (m_EntryBlend > 0.0f) {
		GetPlayer()->SetNextAnimationBlendDuration(m_EntryBlend);
		GetPlayer()->SetNextUpperBodyBlendDuration(duration < 0.0f ? duration : std::min(duration, m_EntryBlend));
	}
	ApplyNamedClip(HasConfiguredAttack() ? m_AnimationClip.c_str() : ClipName);
	// 攻撃時計が0のため、姿勢も先に進めない.
	GetPlayer()->SkipNextAnimationAdvance();
}

// 攻撃設定の読み込み.
void Combat::LoadSettings()
{
	const std::string file_name = GetSettingsFileName();
	if (file_name.empty()) { return; }

	const nlohmann::json data = FileManager::JsonLoad(file_name);
	if (data.empty()) { return; }

	m_ComboStartTime    = data.value("ComboStartTime", m_ComboStartTime);
	m_MinComboTransTime = data.value("MinComboTransTime", m_MinComboTransTime);
	m_ComboEndTime      = data.value("ComboEndTime", m_ComboEndTime);
	m_AnimationClip = data.value("AnimationClip", std::string{});
	m_AnimationSpeed = data.value("AnimationSpeed", 0.0f);

	// ステート定義に登録された攻撃ステートは、クリップ保護と移動・剣判定の個別設定を適用する.
	const ActionTimelineSettings::StateDescriptor* cp_descriptor =
		ActionTimelineSettings::FindStateDescriptorByPath(file_name);
	if (cp_descriptor && cp_descriptor->IsEditable())
	{
		using ActionTimelineSettings::Number;
		using ActionTimelineSettings::StateCapability;
		if (cp_descriptor->HasCapability(StateCapability::ClipAndSpeed))
		{
			if (!m_AnimationClip.empty() && !GetPlayer()->HasNamedClip(m_AnimationClip) &&
				cp_descriptor->DefaultClip[0] != '\0')
			{
				m_AnimationClip = cp_descriptor->DefaultClip;
			}
			m_EntryBlend = Number(data, "EntryBlend", -1.0f, 0.001f, 0.2f);
		}
		if (cp_descriptor->HasCapability(StateCapability::AttackMotion))
		{
			const float rush_distance = Number(data, "RushDistance", -1.0f, 0.0f, 100.0f);
			m_HasRushDistanceOverride = rush_distance >= 0.0f;
			if (m_HasRushDistanceOverride) { m_RushTotalDistance = rush_distance; }
			m_RushPhaseRatio = Number(data, "RushPhase", m_RushPhaseRatio, 0.1f, 1.0f);
		}
		if (cp_descriptor->HasCapability(StateCapability::SwordWindows))
		{
			m_SwordConfig = ActionTimelineSettings::ReadSwordConfig(data);
		}
	}

	if (data.contains("ColliderWindows"))
	{
		for (const nlohmann::json& window : data["ColliderWindows"])
		{
			AddColliderWindow(window.value("start", 0.0f), window.value("duration", 0.1f));
		}
	}
}

// 攻撃判定の区間を追加.
void Combat::AddColliderWindow(float Start, float Duration)
{
	m_ColliderWindows.push_back(ColliderWindow{ Start, Duration, false, false });
}

// 判定区間の更新.
void Combat::ProcessColliderWindows()
{
	m_IsColliderWindowJustStarted = false;
	const bool is_configured_attack = HasConfiguredAttack();
	if (is_configured_attack)
	{
		std::array<SwordTraceTimeSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> times{};
		size_t count = 0;
		m_IsColliderWindowJustStarted = BuildSwordTraceTimeSamples(m_ColliderWindows, m_PreviousTime, m_CurrentTime,
			m_AnimationSpeed, times, count) && count > 0;
		for (ColliderWindow& window : m_ColliderWindows)
		{
			window.IsAct = m_CurrentTime >= window.Start && m_CurrentTime < window.Start + window.Duration;
			window.IsEnd = m_CurrentTime >= window.Start + window.Duration;
		}
		if (!m_IsColliderWindowJustStarted) { GetPlayer()->SetAttackColliderActive(false); }
		return;
	}
	for (ColliderWindow& window : m_ColliderWindows)
	{
		if (window.IsEnd) { continue; }

		if (window.IsAct)
		{
			if (m_CurrentTime >= window.Start + window.Duration)
			{
				GetPlayer()->SetAttackColliderActive(false);
				window.IsAct = false;
				window.IsEnd = true;
			}
		}
		else if (m_CurrentTime >= window.Start + window.Duration)
		{
			window.IsEnd = true;
		}
		else if (m_CurrentTime >= window.Start)
		{
			GetPlayer()->SetAttackColliderActive(true);
			window.IsAct = true;
		}
	}
}

// 両剣の軌跡を登録.
void Combat::QueueSwordTrace()
{
	Player* p_player = GetPlayer();
	std::array<SwordTraceTimeSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> times{};
	std::array<CapsuleCollider::SegmentSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> right{}, left{};
	size_t count = 0;
	if (!std::isfinite(m_TraceFrameDelta) || m_TraceFrameDelta <= 0.0f ||
		!BuildSwordTraceTimeSamples(m_ColliderWindows, m_PreviousTime, m_CurrentTime, m_AnimationSpeed, times, count) || count == 0)
	{
		p_player->SetAttackColliderActive(false);
		return;
	}
	const Transform end_pose = p_player->GetTransform();
	const float yaw_delta = std::remainder(end_pose.Rotation.y - m_TraceFrameStart.Rotation.y, DirectX::XM_2PI);
	for (size_t index = 0; index < count; ++index)
	{
		ColliderWindow& window = m_ColliderWindows[times[index].WindowIndex];
		if (window.ActivationId == 0) { window.ActivationId = p_player->BeginPlayerSwordTraceWindow(); }
		const float fraction = times[index].FrameFraction;
		Transform pose = end_pose;
		pose.Position = {m_TraceFrameStart.Position.x + (end_pose.Position.x - m_TraceFrameStart.Position.x) * fraction,
			m_TraceFrameStart.Position.y + (end_pose.Position.y - m_TraceFrameStart.Position.y) * fraction,
			m_TraceFrameStart.Position.z + (end_pose.Position.z - m_TraceFrameStart.Position.z) * fraction};
		pose.Rotation.y = m_TraceFrameStart.Rotation.y + yaw_delta * fraction;
		if (!p_player->TrySamplePlayerSwordTraceSegment(m_AnimationClip, times[index].StateSeconds * m_AnimationSpeed,
			m_TraceFrameDelta * fraction, pose, fraction, right[index], left[index]))
		{
			p_player->SetAttackColliderActive(false);
			return;
		}
		right[index].SourceActivationId = left[index].SourceActivationId = window.ActivationId;
		ActionTimelineSettings::AdjustSword(right[index], m_SwordConfig.RightRadiusScale, m_SwordConfig.RightShift);
		ActionTimelineSettings::AdjustSword(left[index], m_SwordConfig.LeftRadiusScale, m_SwordConfig.LeftShift);
	}
	p_player->QueuePlayerSwordTrace({right.data(), count}, {left.data(), count});
}

// 次段の入力受付.
bool Combat::UpdateComboInput()
{
	VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
	if (!p_pad)
	{
		m_ComboInputBuffer.Clear();
		return m_IsComboAccepted && m_CurrentTime >= m_MinComboTransTime && !m_IsColliderWindowJustStarted;
	}

	// 受付直前の短いタップも拾う.
	m_ComboInputBuffer.Update(GameTime::GetDeltaTime(), p_pad->IsActionDown(VirtualPad::eGameAction::Attack));

	if (!m_IsComboAccepted
		&& m_CurrentTime >= m_ComboStartTime && m_CurrentTime <= m_ComboEndTime
		&& (p_pad->IsActionPress(VirtualPad::eGameAction::Attack) || m_ComboInputBuffer.Consume()))
	{
		m_IsComboAccepted = true;
		m_ComboInputBuffer.Clear();
	}

	// 出したばかりの判定は、衝突更新を通してから次段へ進む.
	return m_IsComboAccepted && m_CurrentTime >= m_MinComboTransTime && !m_IsColliderWindowJustStarted;
}

// コンボの遷移.
void Combat::UpdateComboTransition(PlayerState::eID NextState)
{
	if (UpdateComboInput())
	{
		GetPlayer()->ChangeState(NextState);
		return;
	}

	if (m_CurrentTime >= m_ComboEndTime && !m_IsColliderWindowJustStarted)
	{
		GetPlayer()->ChangeState(PlayerState::eID::Idle);
	}
}

// 防御入力を確認してから遷移を更新.
void Combat::UpdateComboWithDefense(PlayerState::eID NextState)
{
	// 防御へ抜けた後は旧攻撃の判定/コンボを走らせない.
	if (TryCancelToDefense()) { return; }

	Combat::Update();

	UpdateComboTransition(NextState);
}

// 防御入力で遷移.
bool Combat::TryCancelToDefense()
{
	Player* p_player = GetPlayer();
	VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
	if (!p_player || !p_pad) { return false; }

	// 長い攻撃クリップ中も防御へ抜けられるようにする(同時押しは回避優先).
	if (p_pad->IsActionDown(VirtualPad::eGameAction::Dodge))
	{
		p_player->ChangeState(PlayerState::eID::DodgeExecute);
		return true;
	}

	if (p_pad->IsActionDown(VirtualPad::eGameAction::Parry))
	{
		p_player->ChangeState(PlayerState::eID::Parry);
		return true;
	}

	return false;
}

// コンボ数に合わせて再生速度を変更.
void Combat::ApplyComboSpeedToAnimation()
{
	const float speed = ActionTimelineSettings::CalcCombatPlaybackSpeed(
		HasConfiguredAttack() ? m_AnimationSpeed : 0.0f,
		GetPlayer()->GetCombo());
	GetPlayer()->SetAnimPlaybackSpeed(speed);
}

// 突進方向の決定.
void Combat::DecideRushDirection(bool AllowInputRedirect)
{
	m_IsRushEnabled = false;
	m_IsTargetRush = false;
	const bool is_configured_rush = HasConfiguredAttack();

	DirectX::XMVECTOR v_dir = DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
	bool is_decided = false;

	// 移動入力をカメラ基準のワールド方向へ変換する(3段目の方向転換).
	if (AllowInputRedirect)
	{
		if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>())
		{
			const DirectX::XMFLOAT2 input_vec = p_pad->GetAxisInput(VirtualPad::eGameAxisAction::Move);
			if (input_vec.x * input_vec.x + input_vec.y * input_vec.y > INPUT_EPSILON_SQ)
			{
				if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>())
				{
					if (CameraBase* p_camera = p_camera_manager->GetActive())
					{
						// シェイクで突進方向まで揺れないよう、揺れを含まない基準を使う.
						DirectX::XMFLOAT3 camera_forward = {};
						DirectX::XMFLOAT3 camera_right   = {};
						p_camera->GetMovementBasis(camera_forward, camera_right);
						DirectX::XMVECTOR v_forward = DirectX::XMLoadFloat3(&camera_forward);
						DirectX::XMVECTOR v_right   = DirectX::XMLoadFloat3(&camera_right);
						v_forward = DirectX::XMVector3Normalize(DirectX::XMVectorSetY(v_forward, 0.0f));
						v_right   = DirectX::XMVector3Normalize(DirectX::XMVectorSetY(v_right, 0.0f));

						// 水平基準が不正なら移動方向に使わない.
						const float forward_len_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_forward));
						const float right_len_sq   = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_right));
						const bool basis_is_valid =
							forward_len_sq > 1e-8f && right_len_sq > 1e-8f &&
							std::isfinite(forward_len_sq) && std::isfinite(right_len_sq) &&
							std::isfinite(camera_forward.x) && std::isfinite(camera_forward.z) &&
							std::isfinite(camera_right.x) && std::isfinite(camera_right.z);

						if (basis_is_valid)
						{
							v_dir = DirectX::XMVectorAdd(
								DirectX::XMVectorScale(v_forward, input_vec.y),
								DirectX::XMVectorScale(v_right, input_vec.x));
							is_decided = true;
						}
					}
				}
			}
		}
	}

	// 入力が無ければBoss方向へ向ける.
	bool target_direction_decided = false;
	if (!is_decided)
	{
		if (Boss* p_boss = ServiceLocator::Get<Boss>())
		{
			if (is_configured_rush && !p_boss->GetHealth().IsAlive()) { return; }
			const DirectX::XMFLOAT3 my_pos     = GetPlayer()->GetPosition();
			const DirectX::XMFLOAT3 target_pos = p_boss->GetPosition();
			const DirectX::XMFLOAT3 to_target  = { target_pos.x - my_pos.x, 0.0f, target_pos.z - my_pos.z };
			const float length_sq = to_target.x * to_target.x + to_target.z * to_target.z;

			if (std::isfinite(length_sq) && length_sq > INPUT_EPSILON_SQ)
			{
				const float length = std::sqrt(length_sq);
				v_dir = DirectX::XMVectorSet(to_target.x / length, 0.0f, to_target.z / length, 0.0f);
				is_decided = true;
				target_direction_decided = true;
			}
		}
	}

	if (is_decided)
	{
		DirectX::XMFLOAT3 dir{};
		DirectX::XMStoreFloat3(&dir, DirectX::XMVector3Normalize(v_dir));
		m_RushDirection = dir;
		m_IsRushEnabled = true;
		if (target_direction_decided && is_configured_rush)
		{
			if (Boss* p_boss = ServiceLocator::Get<Boss>())
			{
				const float gap = GetPlayer()->GetBodySurfaceDistanceXZ(*p_boss);
				if (!std::isfinite(gap)) { m_IsRushEnabled = false; return; }
				m_RushTotalDistance = m_HasRushDistanceOverride
					? std::min(m_RushTotalDistance, std::max(0.0f, gap)) : std::max(0.0f, gap);
				m_IsTargetRush = true;
			}
		}

		// 攻撃の向きも突進方向へ合わせる(MoveVec基準のラープ回転を流用. 移動はしない).
		GetPlayer()->SetMoveVec({ dir.x * 0.01f, 0.0f, dir.z * 0.01f }, PlayerAccess::MovementKey{});
	}
}

// 攻撃に合わせて踏み込む.
void Combat::ProcessRushMovement()
{
	if (!m_IsRushEnabled || m_CurrentTime >= m_ComboEndTime) { return; }

	const float delta_time{ GameTime::GetDeltaTime() };
	if (!std::isfinite(delta_time) || delta_time <= 0.0f) { return; }
	if (!std::isfinite(m_CurrentTime) || m_CurrentTime < 0.0f) { return; }
	if (!std::isfinite(m_ComboEndTime) || m_ComboEndTime <= 0.0f) { return; }
	if (!std::isfinite(m_RushTotalDistance) || m_RushTotalDistance <= 0.0f) { return; }
	if (!std::isfinite(m_RushAppliedDistance) || m_RushAppliedDistance < 0.0f ||
		m_RushAppliedDistance > m_RushTotalDistance) { return; }

	// 攻撃全体で進む場合は次の再生時刻、前寄せの場合は現在時刻から累積距離を決める.
	const bool is_full_phase{ m_RushPhaseRatio >= 1.0f };
	float distance_ratio{};
	if (is_full_phase)
	{
		const float playback_speed{ GetPlayer()->GetAnimPlaybackSpeed() };
		if (!std::isfinite(playback_speed) || playback_speed <= 0.0f) { return; }
		const float time_scale{ HasConfiguredAttack() ? playback_speed / m_AnimationSpeed : playback_speed };
		const float next_time{ m_CurrentTime + delta_time * time_scale };
		if (!std::isfinite(next_time)) { return; }
		distance_ratio = ActionTimelineSettings::AttackRushRatio(next_time, m_ComboEndTime, m_RushPhaseRatio);
	}
	else
	{
		const float window{ m_ComboEndTime * m_RushPhaseRatio };
		if (!std::isfinite(window) || window <= 0.0f) { return; }
		distance_ratio = ActionTimelineSettings::AttackRushRatio(m_CurrentTime, m_ComboEndTime, m_RushPhaseRatio);
	}

	float target{ m_RushTotalDistance * distance_ratio };
	if (!std::isfinite(target)) { return; }
	target = std::clamp(target, 0.0f, m_RushTotalDistance);

	float step{ target - m_RushAppliedDistance };
	if (!std::isfinite(step) || step <= 0.0f) { return; }
	if (m_RushAppliedDistance + step > m_RushTotalDistance) { step = m_RushTotalDistance - m_RushAppliedDistance; }
	step = LimitRushStep(step);
	// 接触で止めた移動を、敵が離れた後に取り戻さない.
	if (m_IsTargetRush) { m_RushAppliedDistance = target; }
	if (!std::isfinite(step) || step <= 0.0f) { return; }

	GetPlayer()->AddPosition({ m_RushDirection.x * step, 0.0f, m_RushDirection.z * step });
	m_RushAppliedDistance = is_full_phase || m_IsTargetRush
		? target
		: std::min(m_RushAppliedDistance + step, m_RushTotalDistance);
}

// 相手までの距離で移動量を制限.
float Combat::LimitRushStep(float Step) const
{
	if (!m_IsTargetRush) { return Step; }
	Boss* p_boss = ServiceLocator::Get<Boss>();
	if (!p_boss || !p_boss->GetHealth().IsAlive()) { return 0.0f; }
	const float gap = GetPlayer()->GetBodySurfaceDistanceXZ(*p_boss);
	if (!std::isfinite(gap) || gap <= 0.0f) { return 0.0f; }
	return std::min(Step, gap);
}

} // namespace PlayerState
