#include "stdafx.h"
#include "CameraBase.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <random>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "99_Utility/Transform/Transform.h"

namespace {
	constexpr float DEFAULT_FOVY = DirectX::XMConvertToRadians(50.0f);
	constexpr float DEFAULT_NEAR = 1.0f;
	constexpr float DEFAULT_FAR  = 1000.0f;
}

// 初期化.
CameraBase::CameraBase()
	: m_upTransform	{ std::make_unique<Transform>() }
	, m_LookPos		{ 0.0f, 0.0f, 0.0f }
	, m_View		{}
	, m_Proj		{}
	, m_FovY		{ DEFAULT_FOVY }
	, m_Aspect		{ static_cast<float>(WND_W) / static_cast<float>(WND_H) }
	, m_NearClip	{ DEFAULT_NEAR }
	, m_FarClip		{ DEFAULT_FAR }
	, m_ShakeIntensity     { 0.0f }
	, m_ShakeDuration      { 0.0f }
	, m_ShakeElapsed       { 0.0f }
	, m_IsShakeIndependent { false }
{
}

// 終了.
CameraBase::~CameraBase() = default;

// ビュー・プロジェクション行列の更新.
void CameraBase::UpdateViewProjection()
{
	ViewUpdate();
	ProjectionUpdate();
}

// 視点の取得.
const DirectX::XMFLOAT3& CameraBase::GetPosition() const noexcept
{
	return m_upTransform->Position;
}

// 視点の設定.
void CameraBase::SetPosition(const DirectX::XMFLOAT3& Position) noexcept
{
	m_upTransform->Position = Position;
}

// 注視点の取得.
const DirectX::XMFLOAT3& CameraBase::GetLook() const noexcept
{
	return m_LookPos;
}

// 注視点の設定.
void CameraBase::SetLook(const DirectX::XMFLOAT3& Look) noexcept
{
	m_LookPos = Look;
}

// ビュー行列の取得.
const DirectX::XMMATRIX& CameraBase::GetViewMatrix() const noexcept
{
	return m_View;
}

// プロジェクション行列の取得.
const DirectX::XMMATRIX& CameraBase::GetProjMatrix() const noexcept
{
	return m_Proj;
}

// ビュー・プロジェクション行列の取得.
DirectX::XMMATRIX CameraBase::GetViewProjMatrix() const noexcept
{
	return m_View * m_Proj;
}

// ビュー行列から前方向を取得. 行列が空なら+Zを返す.
DirectX::XMFLOAT3 CameraBase::GetForward() const noexcept
{
	// ビュー行列のZ列が前方向.
	const DirectX::XMVECTOR v_forward_raw = DirectX::XMVectorSet(
		DirectX::XMVectorGetZ(m_View.r[0]),
		DirectX::XMVectorGetZ(m_View.r[1]),
		DirectX::XMVectorGetZ(m_View.r[2]),
		0.0f);

	const DirectX::XMVECTOR v_length_sq = DirectX::XMVector3LengthSq(v_forward_raw);
	if (DirectX::XMVectorGetX(v_length_sq) > 1e-8f)
	{
		const DirectX::XMVECTOR v_forward = DirectX::XMVector3Normalize(v_forward_raw);

		DirectX::XMFLOAT3 forward = {};
		DirectX::XMStoreFloat3(&forward, v_forward);
		return forward;
	}

	return { 0.0f, 0.0f, 1.0f };
}

// ビュー行列から右方向を取得. 行列が空なら+Xを返す.
DirectX::XMFLOAT3 CameraBase::GetRight() const noexcept
{
	// ビュー行列のX列が右方向.
	const DirectX::XMVECTOR v_right_raw = DirectX::XMVectorSet(
		DirectX::XMVectorGetX(m_View.r[0]),
		DirectX::XMVectorGetX(m_View.r[1]),
		DirectX::XMVectorGetX(m_View.r[2]),
		0.0f);

	const DirectX::XMVECTOR v_length_sq = DirectX::XMVector3LengthSq(v_right_raw);
	if (DirectX::XMVectorGetX(v_length_sq) > 1e-8f)
	{
		const DirectX::XMVECTOR v_right = DirectX::XMVector3Normalize(v_right_raw);

		DirectX::XMFLOAT3 right = {};
		DirectX::XMStoreFloat3(&right, v_right);
		return right;
	}

	return { 1.0f, 0.0f, 0.0f };
}

// 回転角から前方向と右方向を取得. LookAtのカメラでは使わない.
void CameraBase::GetBasis(DirectX::XMFLOAT3& Forward, DirectX::XMFLOAT3& Right) const noexcept
{
	const DirectX::XMVECTOR v_rotation = DirectX::XMLoadFloat3(&m_upTransform->Rotation);
	const DirectX::XMMATRIX rotation_matrix = DirectX::XMMatrixRotationRollPitchYawFromVector(v_rotation);

	DirectX::XMStoreFloat3(&Forward, DirectX::XMVector3Normalize(rotation_matrix.r[2]));
	DirectX::XMStoreFloat3(&Right,   DirectX::XMVector3Normalize(rotation_matrix.r[0]));
}

// 入力方向に画面揺れを含めない.
void CameraBase::GetMovementBasis(DirectX::XMFLOAT3& Forward, DirectX::XMFLOAT3& Right) const noexcept
{
	Forward = {};
	Right   = {};

	const DirectX::XMFLOAT3& position = GetPosition();
	const DirectX::XMFLOAT3& look = GetLook();
	const DirectX::XMVECTOR v_position  = DirectX::XMLoadFloat3(&position);
	const DirectX::XMVECTOR v_look      = DirectX::XMLoadFloat3(&look);
	const DirectX::XMVECTOR v_direction = DirectX::XMVectorSubtract(v_look, v_position);
	const DirectX::XMVECTOR v_up        = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

	const float direction_len_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_direction));
	if (!std::isfinite(direction_len_sq) || direction_len_sq <= 1e-8f) { return; }

	// 真上・真下ではLookAtの基底が作れない.
	const float side_len_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(DirectX::XMVector3Cross(v_up, v_direction)));
	if (!std::isfinite(side_len_sq) || side_len_sq <= 1e-8f) { return; }

	const DirectX::XMMATRIX view = DirectX::XMMatrixLookAtLH(v_position, v_look, v_up);

	const DirectX::XMVECTOR v_forward_raw = DirectX::XMVectorSet(
		DirectX::XMVectorGetZ(view.r[0]),
		DirectX::XMVectorGetZ(view.r[1]),
		DirectX::XMVectorGetZ(view.r[2]),
		0.0f);
	const DirectX::XMVECTOR v_right_raw = DirectX::XMVectorSet(
		DirectX::XMVectorGetX(view.r[0]),
		DirectX::XMVectorGetX(view.r[1]),
		DirectX::XMVectorGetX(view.r[2]),
		0.0f);

	if (DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_forward_raw)) <= 1e-8f) { return; }
	if (DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_right_raw)) <= 1e-8f) { return; }

	DirectX::XMStoreFloat3(&Forward, DirectX::XMVector3Normalize(v_forward_raw));
	DirectX::XMStoreFloat3(&Right,   DirectX::XMVector3Normalize(v_right_raw));
}

// Yawの取得.
float CameraBase::GetYaw() const noexcept
{
	return m_upTransform->Rotation.y;
}

// Yawの設定.
void CameraBase::SetYaw(float Yaw) noexcept
{
	m_upTransform->Rotation.y = Yaw;
}

// Pitchの取得.
float CameraBase::GetPitch() const noexcept
{
	return m_upTransform->Rotation.x;
}

// Pitchの設定.
void CameraBase::SetPitch(float Pitch) noexcept
{
	m_upTransform->Rotation.x = Pitch;
}

// 垂直画角の取得.
float CameraBase::GetFovY() const noexcept
{
	return m_FovY;
}

// 垂直画角の設定.
void CameraBase::SetFovY(float FovY) noexcept
{
	m_FovY = FovY;
}

// アスペクト比の設定.
void CameraBase::SetAspect(float Aspect) noexcept
{
	m_Aspect = Aspect;
}

// 画面揺れの開始.
void CameraBase::Shake(float Intensity, float Duration) noexcept
{
	m_ShakeIntensity = Intensity;
	m_ShakeDuration  = Duration;
	m_ShakeElapsed   = 0.0f;
	m_IsShakeIndependent = false;
}

// 独立した乱数による画面揺れの開始.
void CameraBase::ShakeIndependent(float Intensity, float Duration) noexcept
{
	Shake(Intensity, Duration);
	m_IsShakeIndependent = true;
}

// ビュー行列の更新.
void CameraBase::ViewUpdate()
{
	const DirectX::XMFLOAT3 shake_offset = UpdateShake();

	DirectX::XMFLOAT3 shaken_position = m_upTransform->Position;
	shaken_position.x += shake_offset.x;
	shaken_position.y += shake_offset.y;
	shaken_position.z += shake_offset.z;

	DirectX::XMVECTOR v_position = DirectX::XMLoadFloat3(&shaken_position);
	DirectX::XMVECTOR v_look     = DirectX::XMLoadFloat3(&m_LookPos);
	DirectX::XMVECTOR v_up       = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

	m_View = DirectX::XMMatrixLookAtLH(v_position, v_look, v_up);
}

// プロジェクション行列の更新.
void CameraBase::ProjectionUpdate()
{
	m_Proj = DirectX::XMMatrixPerspectiveFovLH(m_FovY, m_Aspect, m_NearClip, m_FarClip);
}

// 画面揺れの更新.
DirectX::XMFLOAT3 CameraBase::UpdateShake() noexcept
{
	if (m_ShakeDuration <= 0.0f || m_ShakeElapsed >= m_ShakeDuration)
	{
		return { 0.0f, 0.0f, 0.0f };
	}

	m_ShakeElapsed += GameTime::GetDeltaTime();

	// 時間経過で揺れ幅を1.0→0.0へ線形に減衰させる.
	const float ratio = 1.0f - std::min(m_ShakeElapsed / m_ShakeDuration, 1.0f);
	const float current_intensity = m_ShakeIntensity * ratio;

	const auto random_offset = [this, current_intensity]() noexcept {
		float t = 0.0f;
		if (m_IsShakeIndependent) {
			static thread_local std::minstd_rand random{
				static_cast<std::minstd_rand::result_type>(std::chrono::steady_clock::now().time_since_epoch().count()) };
			t = std::generate_canonical<float, 24>(random);
		}
		else {
			t = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
		}
		return (t * 2.0f - 1.0f) * current_intensity; // [-current_intensity, current_intensity].
	};

	return { random_offset(), random_offset(), random_offset() };
}
