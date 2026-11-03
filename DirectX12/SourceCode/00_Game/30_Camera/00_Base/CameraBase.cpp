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

CameraBase::CameraBase()
	: m_upTransform	{ std::make_unique<Transform>() }
	, m_LookPos		{ 0.0f, 0.0f, 0.0f }
	, m_View		{}
	, m_Proj		{}
	, m_FovY		{ DEFAULT_FOVY }
	, m_Aspect		{ WND_WF / WND_HF }
	, m_NearClip	{ DEFAULT_NEAR }
	, m_FarClip		{ DEFAULT_FAR }
	, m_ShakeIntensity     { 0.0f }
	, m_ShakeDuration      { 0.0f }
	, m_ShakeElapsed       { 0.0f }
	, m_IsShakeIndependent { false }
{
}

CameraBase::~CameraBase()
{
}

void CameraBase::UpdateViewProjection()
{
	ViewUpdate();
	ProjectionUpdate();
}

const DirectX::XMFLOAT3& CameraBase::GetPosition() const noexcept
{
	return m_upTransform->Position;
}

void CameraBase::SetPosition(const DirectX::XMFLOAT3& Position)
{
	m_upTransform->Position = Position;
}

const DirectX::XMFLOAT3& CameraBase::GetLook() const noexcept
{
	return m_LookPos;
}

void CameraBase::SetLook(const DirectX::XMFLOAT3& Look)
{
	m_LookPos = Look;
}

const DirectX::XMMATRIX& CameraBase::GetViewMatrix() const noexcept
{
	return m_View;
}

const DirectX::XMMATRIX& CameraBase::GetProjMatrix() const noexcept
{
	return m_Proj;
}

DirectX::XMMATRIX CameraBase::GetViewProjMatrix() const noexcept
{
	return m_View * m_Proj;
}

// Forward/Rightを1回の行列生成で両方出す(呼び出し側が2回Getすると行列が2回作っていた).
// ※TransformのEuler角由来. LookAtで視点を作るカメラはGetForward/GetRightを使うこと.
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

// カメラの前・右方向はTransformのEuler角ではなく「実際のビュー行列」由来で返す.
// (ThirdPerson/LockOn等はLookAtで視点を作るためRotationを持たない.
//  Euler由来だと常にワールド固定方向になり、カメラ相対移動が破綻する).
// ViewUpdate()未呼び出し等でビュー行列が空の場合は既定の+Z前方/+X右へフォールバックする.

DirectX::XMFLOAT3 CameraBase::GetForward() const noexcept
{
	// XMMatrixLookAtLH(実装:XMMatrixLookToLH)は基底ベクトルを行として組んだ後、
	// 最後にXMMatrixTranspose()で転置してから返す(平行移動を最終行へ集約するため).
	// そのため出来上がったView行列では、前方向(Forward)は「行」ではなく
	// 各行のz成分を並べた「列」(m_View.r[0].z, r[1].z, r[2].z)に入っている.
	// (誤って行r[2]をそのまま使うと、カメラYaw回転時に実際の前方向と食い違う
	//  別のベクトルを返してしまい、カメラ相対移動が実カメラ向きに追従しなくなる).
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

DirectX::XMFLOAT3 CameraBase::GetRight() const noexcept
{
	// GetForward()と同じ理由で、右方向(Right)は各行のx成分を並べた列
	// (m_View.r[0].x, r[1].x, r[2].x)から復元する必要がある.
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

float CameraBase::GetYaw() const noexcept
{
	return m_upTransform->Rotation.y;
}

void CameraBase::SetYaw(float Yaw) noexcept
{
	m_upTransform->Rotation.y = Yaw;
}

float CameraBase::GetPitch() const noexcept
{
	return m_upTransform->Rotation.x;
}

void CameraBase::SetPitch(float Pitch) noexcept
{
	m_upTransform->Rotation.x = Pitch;
}

float CameraBase::GetFovY() const noexcept
{
	return m_FovY;
}

void CameraBase::SetFovY(float FovY) noexcept
{
	m_FovY = FovY;
}

void CameraBase::SetAspect(float Aspect) noexcept
{
	m_Aspect = Aspect;
}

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

void CameraBase::ProjectionUpdate()
{
	m_Proj = DirectX::XMMatrixPerspectiveFovLH(m_FovY, m_Aspect, m_NearClip, m_FarClip);
}

void CameraBase::Shake(float Intensity, float Duration) noexcept
{
	m_ShakeIntensity = Intensity;
	m_ShakeDuration  = Duration;
	m_ShakeElapsed   = 0.0f;
	m_IsShakeIndependent = false;
}

void CameraBase::ShakeIndependent(float Intensity, float Duration) noexcept
{
	Shake(Intensity, Duration);
	m_IsShakeIndependent = true;
}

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
