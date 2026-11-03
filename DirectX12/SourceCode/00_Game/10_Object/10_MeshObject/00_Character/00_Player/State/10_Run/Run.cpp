#include "Run.h"

#include <cmath>

#include "Constant.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

#if _DEBUG
#include "99_Utility/Debug/Log/DebugLog.h"
#endif

namespace {
	constexpr float RUN_CLIP_SPEED = 8.0f; // 走りモーションの接地速度(単位/秒).

#if _DEBUG
	// 移動診断の出力間隔(フレーム).
	constexpr int MOVE_DEBUG_LOG_INTERVAL = 30;
#endif
}

namespace PlayerState {

// 初期化.
Run::Run(Player* pOwner) noexcept
	: PlayerStateBase ( pOwner )
{
}

// 走り開始.
void Run::Enter()
{
	ApplyNamedClip("player_run_speed8_stride_v4");
	SetAnimSpeed(1.0f); // 前Stateの倍率を持ち越さない.
}

// 走り中の入力を確認.
void Run::Update()
{
	if (TryStartCombatAction()) { return; }

	CalculateMoveVec();
}

// 移動量に合わせて向きと再生速度を更新.
void Run::LateUpdate()
{
	Player* p_player = GetPlayer();
	if (!p_player || p_player->GetCurrentStateID() != PlayerState::eID::Run) { return; }

	// 不正な移動が向きへ波及しないよう先に弾く.
	const DirectX::XMFLOAT3& move = p_player->GetMoveVec();
	if (!std::isfinite(move.x) || !std::isfinite(move.z)) {
		SetAnimSpeed(0.0f);
		return;
	}

	PlayerStateBase::LateUpdate();

	UpdateAnimSpeed(move);
	p_player->AddPosition(move);
}

// 走り終了.
void Run::Exit() noexcept
{
	SetAnimSpeed(1.0f); // 攻撃・回避クリップに倍率を持ち越さない.
}

// カメラ基準の入力から移動量を算出.
void Run::CalculateMoveVec()
{
	GetPlayer()->SetMoveVec({}, PlayerAccess::MovementKey{});

	VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
	if (!p_pad) { return; }

	const DirectX::XMFLOAT2 input_vec = p_pad->GetAxisInput(VirtualPad::eGameAxisAction::Move);

	// 入力が無くなったら待機へ遷移.
	if (input_vec.x * input_vec.x + input_vec.y * input_vec.y <= INPUT_EPSILON_SQ)
	{
		GetPlayer()->ChangeState(PlayerState::eID::Idle);
		return;
	}

	CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>();
	CameraBase* p_active_camera = p_camera_manager ? p_camera_manager->GetActive() : nullptr;
	if (!p_active_camera) { return; }

	// シェイクが移動方向に影響しないよう、揺れを含まない基準を使う.
	DirectX::XMFLOAT3 camera_forward = {};
	DirectX::XMFLOAT3 camera_right   = {};
	p_active_camera->GetMovementBasis(camera_forward, camera_right);
	DirectX::XMVECTOR v_forward = DirectX::XMLoadFloat3(&camera_forward);
	DirectX::XMVECTOR v_right   = DirectX::XMLoadFloat3(&camera_right);
	v_forward = DirectX::XMVector3Normalize(DirectX::XMVectorSetY(v_forward, 0.0f));
	v_right   = DirectX::XMVector3Normalize(DirectX::XMVectorSetY(v_right, 0.0f));

	// 真上・真下を向くなど、水平な移動方向を求められない場合を除く.
	const float forward_len_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_forward));
	const float right_len_sq   = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_right));
	const bool basis_is_valid =
		forward_len_sq > 1e-8f && right_len_sq > 1e-8f &&
		std::isfinite(forward_len_sq) && std::isfinite(right_len_sq) &&
		std::isfinite(camera_forward.x) && std::isfinite(camera_forward.z) &&
		std::isfinite(camera_right.x) && std::isfinite(camera_right.z);

	if (!basis_is_valid)
	{
		// カメラ基準が使えなければ移動を止める.
		GetPlayer()->SetMoveVec({}, PlayerAccess::MovementKey{});
		return;
	}

	// カメラ基準で移動方向を算出.
	DirectX::XMVECTOR v_move = DirectX::XMVectorAdd(
		DirectX::XMVectorScale(v_forward, input_vec.y),
		DirectX::XMVectorScale(v_right, input_vec.x));
	const float move_length_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_move));
	if (move_length_sq > 1.0f) {
		v_move = DirectX::XMVectorScale(v_move, 1.0f / std::sqrt(move_length_sq));
	}

	const float speed_and_delta = GetPlayer()->GetRunMoveSpeed() * GameTime::GetDeltaTime();
	v_move = DirectX::XMVectorScale(v_move, speed_and_delta);

	DirectX::XMFLOAT3 move_vec = {};
	DirectX::XMStoreFloat3(&move_vec, v_move);

#if _DEBUG
	LogMovement(*p_active_camera, camera_forward.z, input_vec, move_vec);
#endif

	GetPlayer()->SetMoveVec(move_vec, PlayerAccess::MovementKey{});
}

// 移動量に合わせて再生速度を更新.
void Run::UpdateAnimSpeed(const DirectX::XMFLOAT3& Move)
{
#if _DEBUG
	if (TryApplyManualAnimSpeed()) { return; }
#endif

	const float delta_time = GameTime::GetDeltaTime();
	const float distance = std::hypot(Move.x, Move.z);
	if (!std::isfinite(delta_time) || delta_time <= 1e-6f) { return; }

	// 実際の移動速度をモーションの接地速度に合わせる.
	const float speed = (distance <= 1e-6f) ? 0.0f : (distance / (delta_time * RUN_CLIP_SPEED));
	SetAnimSpeed(speed);
}

// 再生速度の設定.
void Run::SetAnimSpeed(float Speed) noexcept
{
	GetPlayer()->SetAnimPlaybackSpeed(Speed);
#if _DEBUG
	GetPlayer()->SetDebugRunAnimSpeed(Speed);
#endif
}

#if _DEBUG
// 手動設定が有効なら再生速度を設定.
bool Run::TryApplyManualAnimSpeed() noexcept
{
	if (GetPlayer()->IsRunAutoAnimSpeed()) { return false; }
	SetAnimSpeed(GetPlayer()->GetRunManualAnimSpeed());
	return true;
}

// 移動方向の診断ログを出力.
void Run::LogMovement(const CameraBase& Camera, float ForwardZ,
	const DirectX::XMFLOAT2& Input, const DirectX::XMFLOAT3& Move)
{
	// 移動方向を追えるよう、カメラ・入力・移動量を記録.
	static int s_debug_log_frame = 0;
	if (++s_debug_log_frame % MOVE_DEBUG_LOG_INTERVAL == 0)
	{
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogInfo(
				"MoveDebug camYaw=" + std::to_string(Camera.GetYaw() * 57.2958f) +
				"deg camFwdZ=" + std::to_string(ForwardZ) +
				" in=(" + std::to_string(Input.x) + "," + std::to_string(Input.y) + ")" +
				" move=(" + std::to_string(Move.x) + "," + std::to_string(Move.z) + ")");
		}
	}
}
#endif

} // namespace PlayerState
