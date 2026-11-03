#include "stdafx.h"
#include "ThirdPersonCamera.h"

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/50_Input/Input.h"
#include "99_Utility/DirectXMath/DirectXMathExpansion.h"
#include "99_Utility/Settings/SettingsManager.h"

namespace {
	constexpr float DEFAULT_DISTANCE    = 15.0f;
	constexpr float DEFAULT_ORBIT_SPEED = 2.0f;
	constexpr float PITCH_LIMIT_MIN     = -DirectX::XM_PIDIV2 * 0.05f;
	constexpr float PITCH_LIMIT_MAX     =  DirectX::XM_PIDIV2 * 0.6f;
	// マウス1ピクセルあたりの回転量(ラジアン)の既定値. Settings.jsonで永続化可能.
	constexpr float MOUSE_ROTATION_SPEED = 0.0035f;

	bool IsOwnForeground()
	{
		HWND foreground = GetForegroundWindow();
		if (foreground == nullptr) { return false; }
		return GetWindowThreadProcessId(foreground, nullptr) == GetCurrentThreadId();
	}
}

// 初期化.
ThirdPersonCamera::ThirdPersonCamera()
	: CameraBase{}
	, m_TargetPosition	{ 0.0f, 0.0f, 0.0f }
	, m_LookOffset		{ 0.0f, 2.5f, 0.0f }
	, m_Distance		{ DEFAULT_DISTANCE }
	, m_OrbitSpeed		{ DEFAULT_ORBIT_SPEED }
	, m_MouseRotationSpeed { MOUSE_ROTATION_SPEED }
{
	// マウス回転係数はSettings.jsonから復元(未設定なら既定値).
	m_MouseRotationSpeed = SettingsManager::Instance().Get<float>(
		"camera.mouse_rotation_speed", MOUSE_ROTATION_SPEED);
}

// 終了.
ThirdPersonCamera::~ThirdPersonCamera()
{
}

void ThirdPersonCamera::SetTargetPosition(const DirectX::XMFLOAT3& Position) noexcept
{
	m_TargetPosition = Position;
}

bool ThirdPersonCamera::RefreshFollowTarget(const DirectX::XMFLOAT3& Position) noexcept
{
	const float delta_x = Position.x - m_TargetPosition.x;
	const float delta_y = Position.y - m_TargetPosition.y;
	const float delta_z = Position.z - m_TargetPosition.z;
	if (delta_x == 0.0f && delta_y == 0.0f && delta_z == 0.0f) { return false; }
	m_TargetPosition = Position;
	DirectX::XMFLOAT3 position = GetPosition();
	position.x += delta_x;
	position.y += delta_y;
	position.z += delta_z;
	SetPosition(position);
	DirectX::XMFLOAT3 look = GetLook();
	look.x += delta_x;
	look.y += delta_y;
	look.z += delta_z;
	SetLook(look);
	// 評価済みビューを逆平行移動でずらす(再評価すると入力・シェイクが二重に進む).
	m_View = DirectX::XMMatrixTranslation(-delta_x, -delta_y, -delta_z) * m_View;
	return true;
}

void ThirdPersonCamera::SetLookOffset(const DirectX::XMFLOAT3& Offset) noexcept
{
	m_LookOffset = Offset;
}

void ThirdPersonCamera::SetDistance(float Distance) noexcept
{
	m_Distance = Distance;
}

void ThirdPersonCamera::SetOrbitSpeed(float Speed) noexcept
{
	m_OrbitSpeed = Speed;
}

#if _DEBUG
bool ThirdPersonCamera::ms_IsCursorTrackingEnabled = false;
#endif

void ThirdPersonCamera::OnActivated()
{
#if _DEBUG
	if (!ms_IsCursorTrackingEnabled) { return; }
#endif
	// 別アプリの操作中はカーソルに触れない.
	if (IsOwnForeground() == false) { return; }
	// カーソルを隠し、毎フレーム中央に固定する
	// (ウィンドウ端・画面端でカーソルが止まって回転できなくなるのを防ぐため).
	Input::SetShowCursor(false);
	Input::SetCenterMouseCursor(true);
	Input::CenterMouseCursor();
}

void ThirdPersonCamera::OnDeactivated()
{
	Input::SetCenterMouseCursor(false);
	if (IsOwnForeground()) {
		Input::SetShowCursor(true);
	}
}

// 更新.
void ThirdPersonCamera::Update()
{
	const float delta_time = GameTime::GetDeltaTime();

	float yaw   = GetYaw();
	float pitch = GetPitch();

#if _DEBUG
	// カーソルトラッキング無効時はマウス視点操作自体を丸ごとスキップする
	// (実際のユーザーカーソルを一切奪わない. 矢印キーでの周回は下で引き続き使える).
	if (!ms_IsCursorTrackingEnabled) {
		if (Input::IsCenterMouseCursor()) {
			Input::SetCenterMouseCursor(false);
			if (IsOwnForeground()) {
				Input::SetShowCursor(true);
			}
		}
	}
	else
#endif
	{
		// 表示の復帰はMouse::Updateに任せる.
		if (IsOwnForeground() == false) {
			if (Input::IsCenterMouseCursor()) {
				Input::SetCenterMouseCursor(false);
			}
		}
		else {
			// マウス移動量でターゲットを軸に周回する.
			// 左Alt押下中・ポーズ中はカーソル固定を解除してUI操作できるようにする(回転も停止).
			const bool is_alt_held = (GetAsyncKeyState(VK_LMENU) & 0x8000) != 0;
			if (is_alt_held || GameTime::IsPaused()) {
				if (Input::IsCenterMouseCursor()) {
					Input::SetCenterMouseCursor(false);
					Input::SetShowCursor(true);
				}
			}
			else if (Input::IsCenterMouseCursor() == false) {
				Input::SetShowCursor(false);
				Input::SetCenterMouseCursor(true);
				Input::CenterMouseCursor();
			}

			if (is_alt_held == false && GameTime::IsPaused() == false) {
				const DirectX::XMFLOAT2 cursor_delta = Input::GetClientCursorDelta();
				yaw   += cursor_delta.x * m_MouseRotationSpeed;
				pitch += cursor_delta.y * m_MouseRotationSpeed;
				Input::CenterMouseCursor();
			}
		}
	}

	// 矢印キーでも周回できる(デバッグ用の予備操作として共存).
	if (GetAsyncKeyState(VK_LEFT)  & 0x8000) { yaw   -= m_OrbitSpeed * delta_time; }
	if (GetAsyncKeyState(VK_RIGHT) & 0x8000) { yaw   += m_OrbitSpeed * delta_time; }
	if (GetAsyncKeyState(VK_UP)    & 0x8000) { pitch -= m_OrbitSpeed * delta_time; }
	if (GetAsyncKeyState(VK_DOWN)  & 0x8000) { pitch += m_OrbitSpeed * delta_time; }

	pitch = std::clamp(pitch, PITCH_LIMIT_MIN, PITCH_LIMIT_MAX);

	SetYaw(yaw);
	SetPitch(pitch);

	// 注視点 = ターゲット座標 + オフセット.
	DirectX::XMFLOAT3 look_pos = m_TargetPosition + m_LookOffset;

	// Yaw・Pitchから注視点を基準にした位置を算出.
	DirectX::XMVECTOR v_rotation = DirectX::XMVectorSet(pitch, yaw, 0.0f, 0.0f);
	DirectX::XMMATRIX rotation_matrix = DirectX::XMMatrixRotationRollPitchYawFromVector(v_rotation);
	DirectX::XMVECTOR v_back = DirectX::XMVectorScale(rotation_matrix.r[2], -m_Distance);

	DirectX::XMVECTOR v_look     = DirectX::XMLoadFloat3(&look_pos);
	DirectX::XMVECTOR v_position = DirectX::XMVectorAdd(v_look, v_back);

	DirectX::XMFLOAT3 position = {};
	DirectX::XMStoreFloat3(&position, v_position);

	SetPosition(position);
	SetLook(look_pos);

	UpdateViewProjection();
}
