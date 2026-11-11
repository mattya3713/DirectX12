#include "stdafx.h"
#include "LockOnCamera.h"

#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "00_Game/00_GameLoop/Time/GameTime.h"

namespace {
	// 旧PlayerのScale3を現行の1.36へ合わせる.
	constexpr float LEGACY_SPACE_SCALE = 1.36f / 3.0f;
	constexpr float DEFAULT_DISTANCE    = 17.3f * LEGACY_SPACE_SCALE;
	constexpr float DEFAULT_HEIGHT      = 5.6f * LEGACY_SPACE_SCALE;
	constexpr float DEFAULT_FOLLOW_SPEED = 5.2f;
	// PlayerとBossがほぼ同位置とみなす閾値(方向確定不能時の既存向き維持用).
	constexpr float MIN_SEPARATION_SQ   = 0.0001f;
	constexpr float FRAMING_NDC_LIMIT   = 0.85f;

	// 比較用の周回チューニング. 遮蔽回避を保証する値ではない.
	constexpr float COMPARE_GAP_MIN      = 0.12f;
	constexpr float COMPARE_GAP_MAX      = 0.16f;
	constexpr float COMPARE_GAP_TARGET   = 0.14f;
	constexpr float COMPARE_STEP_DEG     = 2.5f;
	constexpr int   COMPARE_STEP_COUNT   = 32;
	constexpr float COMPARE_SMOOTH_RATE  = 6.0f;
	constexpr float COMPARE_MAX_TURN_DEG = 45.0f;
	constexpr float COMPARE_MAX_DELTA    = 0.1f;

	bool IsFinitePosition(const DirectX::XMFLOAT3& Position) noexcept
	{
		return std::isfinite(Position.x) && std::isfinite(Position.y) && std::isfinite(Position.z);
	}

	bool IsValidView(const DirectX::XMFLOAT3& Eye, const DirectX::XMFLOAT3& Look) noexcept
	{
		if (!IsFinitePosition(Eye) || !IsFinitePosition(Look)) { return false; }
		const float dx = Look.x - Eye.x;
		const float dy = Look.y - Eye.y;
		const float dz = Look.z - Eye.z;
		const float horizontal_sq = dx * dx + dz * dz;
		const float length_sq = horizontal_sq + dy * dy;
		return std::isfinite(length_sq) && horizontal_sq > 1e-8f;
	}

	bool FitsSubjects(const DirectX::XMFLOAT3& Eye, const DirectX::XMFLOAT3& Look,
		const DirectX::XMFLOAT3& Player, const DirectX::XMFLOAT3& Boss, float PlayerHeight, float BossHeight,
		float Fov, float Aspect, float Near, float Far) noexcept
	{
		if (!IsValidView(Eye, Look)) { return false; }
		const DirectX::XMMATRIX vp = DirectX::XMMatrixLookAtLH(DirectX::XMLoadFloat3(&Eye),
			DirectX::XMLoadFloat3(&Look), DirectX::XMVectorSet(0, 1, 0, 0)) *
			DirectX::XMMatrixPerspectiveFovLH(Fov, Aspect, Near, Far);
		const DirectX::XMFLOAT3 points[] = { Player, { Player.x, Player.y + PlayerHeight, Player.z },
			Boss, { Boss.x, Boss.y + BossHeight, Boss.z } };
		for (const auto& point : points)
		{
			const DirectX::XMVECTOR clip = DirectX::XMVector4Transform(DirectX::XMVectorSet(point.x, point.y, point.z, 1), vp);
			const float w = DirectX::XMVectorGetW(clip);
			if (!std::isfinite(w) || w <= 0.0f) { return false; }
			const float x = DirectX::XMVectorGetX(clip) / w;
			const float y = DirectX::XMVectorGetY(clip) / w;
			const float z = DirectX::XMVectorGetZ(clip) / w;
			if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
				std::fabs(x) > FRAMING_NDC_LIMIT || std::fabs(y) > FRAMING_NDC_LIMIT || z < 0.0f || z > 1.0f) { return false; }
		}
		return true;
	}

	bool FitSubjectsAlongView(const DirectX::XMFLOAT3& Eye, const DirectX::XMFLOAT3& Look,
		const DirectX::XMFLOAT3& Player, const DirectX::XMFLOAT3& Boss, float PlayerHeight, float BossHeight,
		float Fov, float Aspect, float Near, float Far, DirectX::XMFLOAT3& OutEye) noexcept
	{
		if (!IsValidView(Eye, Look)) { return false; }
		const DirectX::XMVECTOR eye = DirectX::XMLoadFloat3(&Eye);
		const DirectX::XMVECTOR forward = DirectX::XMVector3Normalize(DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&Look), eye));
		const DirectX::XMMATRIX view = DirectX::XMMatrixLookToLH(eye, forward, DirectX::XMVectorSet(0, 1, 0, 0));
		const float vertical_slope = std::tan(Fov * 0.5f) * FRAMING_NDC_LIMIT;
		const float horizontal_slope = vertical_slope * Aspect;
		if (!std::isfinite(horizontal_slope) || !std::isfinite(vertical_slope) ||
			horizontal_slope <= 0.0f || vertical_slope <= 0.0f) { return false; }
		float retreat = 0.0f;
		float far_limit = Far;
		const DirectX::XMFLOAT3 points[] = { Player, { Player.x, Player.y + PlayerHeight, Player.z },
			Boss, { Boss.x, Boss.y + BossHeight, Boss.z } };
		for (const auto& point : points) {
			DirectX::XMFLOAT3 local{};
			DirectX::XMStoreFloat3(&local, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&point), view));
			if (!IsFinitePosition(local)) { return false; }
			retreat = (std::max)(retreat, (std::max)(std::fabs(local.x) / horizontal_slope,
				(std::max)(std::fabs(local.y) / vertical_slope, Near)) - local.z);
			far_limit = (std::min)(far_limit, Far - local.z);
		}
		if (!std::isfinite(retreat) || retreat > far_limit) { return false; }
		// 視線に沿って必要な分だけ引き、構図の境界で位置が跳ばないようにする.
		DirectX::XMStoreFloat3(&OutEye, DirectX::XMVectorSubtract(eye, DirectX::XMVectorScale(forward, retreat)));
		return IsValidView(OutEye, Look);
	}

	// 角度0が通常のPlayer後方位置になるよう、水平だけを正側へ回す.
	DirectX::XMFLOAT3 OrbitEye(const DirectX::XMFLOAT3& Player, float DirX, float DirZ, float Distance, float Height, float Angle) noexcept
	{
		const float cos_angle = std::cos(Angle);
		const float sin_angle = std::sin(Angle);

		DirectX::XMFLOAT3 eye{};
		eye.x = Player.x - DirX * Distance * cos_angle + DirZ * Distance * sin_angle;
		eye.y = Player.y + Height;
		eye.z = Player.z - DirZ * Distance * cos_angle - DirX * Distance * sin_angle;
		return eye;
	}

	// 検索用のView-Projectionを作る. 既存のView/Projは触らない.
	bool TryMakeViewProjection(
		const DirectX::XMFLOAT3& Eye,
		const DirectX::XMFLOAT3& Look,
		float FovY,
		float Aspect,
		float NearClip,
		float FarClip,
		DirectX::XMMATRIX& OutViewProjection) noexcept
	{
		if (!IsFinitePosition(Eye) || !IsFinitePosition(Look)) { return false; }

		const float dir_x = Look.x - Eye.x;
		const float dir_y = Look.y - Eye.y;
		const float dir_z = Look.z - Eye.z;
		const float dir_sq = dir_x * dir_x + dir_y * dir_y + dir_z * dir_z;
		if (!std::isfinite(dir_sq) || dir_sq <= 1e-8f) { return false; }

		// 真上・真下ではLookAtの基底が作れない.
		const float side_sq = dir_x * dir_x + dir_z * dir_z;
		if (!std::isfinite(side_sq) || side_sq <= 1e-8f) { return false; }

		const DirectX::XMVECTOR v_eye  = DirectX::XMLoadFloat3(&Eye);
		const DirectX::XMVECTOR v_look = DirectX::XMLoadFloat3(&Look);
		const DirectX::XMVECTOR v_up   = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

		const DirectX::XMMATRIX view = DirectX::XMMatrixLookAtLH(v_eye, v_look, v_up);
		const DirectX::XMMATRIX projection = DirectX::XMMatrixPerspectiveFovLH(FovY, Aspect, NearClip, FarClip);
		OutViewProjection = view * projection;
		return true;
	}

	// 一時行列でルート点をNDCへ射影する.
	bool ProjectRootNdcX(const DirectX::XMFLOAT3& Root, const DirectX::XMMATRIX& ViewProjection, float& OutNdcX) noexcept
	{
		if (!IsFinitePosition(Root)) { return false; }
		const DirectX::XMVECTOR v_root = DirectX::XMVectorSet(Root.x, Root.y, Root.z, 1.0f);
		const DirectX::XMVECTOR v_clip = DirectX::XMVector4Transform(v_root, ViewProjection);
		const float w = DirectX::XMVectorGetW(v_clip);
		if (!std::isfinite(w) || w <= 0.0f) { return false; }

		const float ndc_x = DirectX::XMVectorGetX(v_clip) / w;
		if (!std::isfinite(ndc_x)) { return false; }

		OutNdcX = ndc_x;
		return true;
	}

	bool ComputeRootGap(
		const DirectX::XMFLOAT3& Player,
		const DirectX::XMFLOAT3& Boss,
		const DirectX::XMFLOAT3& Look,
		float DirX,
		float DirZ,
		float Distance,
		float Height,
		float Angle,
		float FovY,
		float Aspect,
		float NearClip,
		float FarClip,
		float& OutGap) noexcept
	{
		const DirectX::XMFLOAT3 eye = OrbitEye(Player, DirX, DirZ, Distance, Height, Angle);
		if (!IsFinitePosition(Player)) { return false; }
		DirectX::XMMATRIX view_projection{};
		if (!TryMakeViewProjection(eye, Look, FovY, Aspect, NearClip, FarClip, view_projection)) { return false; }

		float player_x = 0.0f;
		float boss_x   = 0.0f;
		if (!ProjectRootNdcX(Player, view_projection, player_x)) { return false; }
		if (!ProjectRootNdcX(Boss, view_projection, boss_x)) { return false; }

		OutGap = std::fabs(boss_x - player_x);
		return std::isfinite(OutGap);
	}

	// 比較有効時の追従にも同じ安全なdtを使う.
	float GetCompareDeltaTime() noexcept
	{
		const float delta_time = GameTime::GetDeltaTime();
		if (!std::isfinite(delta_time) || delta_time <= 0.0f) { return 0.0f; }
		return delta_time > COMPARE_MAX_DELTA ? COMPARE_MAX_DELTA : delta_time;
	}
}

// 初期化.
LockOnCamera::LockOnCamera()
	: CameraBase					{ }
	, m_PlayerPosition				{ 0.0f, 0.0f, 0.0f }
	, m_BossPosition				{ 0.0f, 0.0f, 1.0f }
	, m_LookOffset					{ 0.0f, 8.1f * LEGACY_SPACE_SCALE, 0.0f }
	, m_LastDirection				{ 0.0f, 1.0f }
	, m_Distance					{ DEFAULT_DISTANCE }
	, m_Height						{ DEFAULT_HEIGHT }
	, m_FollowSpeed					{ DEFAULT_FOLLOW_SPEED }
	, m_LookLerp					{ 0.83f }
	, m_PlayerHeight				{ 0.0f }
	, m_BossHeight					{ 0.0f }
	, m_IsInitialized				{ false }
	, m_IsFramingCompareEnabled		{ false }
	, m_CompareAngle				{ 0.0f }
	, m_CompareTargetAngle			{ 0.0f }
{
	SetFovY(DirectX::XMConvertToRadians(50.0f));
#if defined(_DEBUG)
	char compare[2]{};
	std::size_t required_size = 0;
	const errno_t result = getenv_s(&required_size, compare, sizeof(compare), "SENZAN_LOCKON_FRAMING_COMPARE");
	m_IsFramingCompareEnabled = (result == 0 && required_size == 2 && compare[0] == '1');
#endif
}

// 有効化.
void LockOnCamera::OnActivated()
{
	if (m_IsFramingCompareEnabled == false) { return; }

	m_CompareAngle       = 0.0f;
	m_CompareTargetAngle = 0.0f;
	m_IsInitialized      = false;
}

// 追従対象(Player)の座標を設定.
void LockOnCamera::SetPlayerPosition(const DirectX::XMFLOAT3& Position) noexcept
{
	m_PlayerPosition = Position;
}

// 注視対象(Boss)の座標を設定.
void LockOnCamera::SetBossPosition(const DirectX::XMFLOAT3& Position) noexcept
{
	m_BossPosition = Position;
}

// 被写体の高さを設定.
void LockOnCamera::SetSubjectHeights(float PlayerHeight, float BossHeight) noexcept
{
	m_PlayerHeight = std::isfinite(PlayerHeight) && PlayerHeight > 0.0f ? PlayerHeight : 0.0f;
	m_BossHeight = std::isfinite(BossHeight) && BossHeight > 0.0f ? BossHeight : 0.0f;
}

// Boss注視点の高さオフセットを設定.
void LockOnCamera::SetLookOffset(const DirectX::XMFLOAT3& Offset) noexcept
{
	m_LookOffset = Offset;
}

// Playerからの追従距離を設定.
void LockOnCamera::SetDistance(float Distance) noexcept
{
	m_Distance = Distance;
}

// カメラの高さオフセットを設定.
void LockOnCamera::SetHeight(float Height) noexcept
{
	m_Height = Height;
}

// 追従補間速度を設定.
void LockOnCamera::SetFollowSpeed(float Speed) noexcept
{
	m_FollowSpeed = Speed;
}

// 更新.
void LockOnCamera::Update()
{
	if (m_IsFramingCompareEnabled) {
		UpdateFramingCompare();
		return;
	}

	// 不正な入力では直前の構図を保つ.
	const float delta_time = GameTime::GetDeltaTime();
	if (!std::isfinite(delta_time) || delta_time < 0.0f) { return; }
	if (!IsFinitePosition(m_PlayerPosition) || !IsFinitePosition(m_BossPosition) ||
		!IsFinitePosition(m_LookOffset) || !std::isfinite(m_Distance) ||
		!std::isfinite(m_Height) || !std::isfinite(m_FollowSpeed)) { return; }

	// Bossを画面内に収めるため、PlayerからBossへ向う水平方向の逆側にカメラを置く.
	const float to_boss_x = m_BossPosition.x - m_PlayerPosition.x;
	const float to_boss_z = m_BossPosition.z - m_PlayerPosition.z;
	const float separation_sq = to_boss_x * to_boss_x + to_boss_z * to_boss_z;
	if (!std::isfinite(separation_sq)) { return; }

	// 同位置に重なって向きが決まらないフレームは、直前の向きをそのまま使う.
	const float separation{ std::sqrt(separation_sq) };
	float dir_x{ m_LastDirection.x };
	float dir_z{ m_LastDirection.y };
	if (separation_sq > MIN_SEPARATION_SQ) {
		dir_x = to_boss_x / separation;
		dir_z = to_boss_z / separation;
		m_LastDirection = { dir_x, dir_z };
	}

	DirectX::XMFLOAT3 desired_position{};
	desired_position.x = m_PlayerPosition.x - dir_x * m_Distance;
	const float close_height = 2.0f * LEGACY_SPACE_SCALE * LEGACY_SPACE_SCALE / (separation + LEGACY_SPACE_SCALE);
	desired_position.y = m_PlayerPosition.y + m_Height + close_height;
	desired_position.z = m_PlayerPosition.z - dir_z * m_Distance;

	DirectX::XMFLOAT3 look_pos{};
	look_pos.x = m_PlayerPosition.x + (m_BossPosition.x - m_PlayerPosition.x) * m_LookLerp + m_LookOffset.x;
	look_pos.y = m_PlayerPosition.y + (m_BossPosition.y - m_PlayerPosition.y) * m_LookLerp + m_LookOffset.y;
	look_pos.z = m_PlayerPosition.z + (m_BossPosition.z - m_PlayerPosition.z) * m_LookLerp + m_LookOffset.z;
	if (!IsValidView(desired_position, look_pos)) { return; }
	bool airborne_framing = false;
	if (m_BossPosition.y > m_PlayerPosition.y + 0.05f && m_PlayerHeight > 0.0f && m_BossHeight > 0.0f)
	{
		DirectX::XMFLOAT3 air_look = look_pos;
		air_look.y = (m_PlayerPosition.y + (std::max)(m_PlayerPosition.y + m_PlayerHeight, m_BossPosition.y + m_BossHeight)) * 0.5f;
		for (int step = 0; step <= 32; ++step)
		{
			const float distance = m_Distance * (1.0f + static_cast<float>(step) * 0.125f);
			DirectX::XMFLOAT3 eye = desired_position;
			eye.x = m_PlayerPosition.x - dir_x * distance;
			eye.z = m_PlayerPosition.z - dir_z * distance;
			if (FitsSubjects(eye, air_look, m_PlayerPosition, m_BossPosition, m_PlayerHeight, m_BossHeight,
				m_FovY, m_Aspect, m_NearClip, m_FarClip))
			{
				desired_position = eye;
				look_pos = air_look;
				airborne_framing = true;
				break;
			}
		}
	}

	// 初回の原点からの飛び込みは避ける.
	if (m_IsInitialized == false) {
		SetPosition(desired_position);
		m_IsInitialized = true;
	}
	else {
		const float t = std::clamp(m_FollowSpeed * delta_time, 0.0f, 1.0f);

		DirectX::XMFLOAT3 position = GetPosition();
		position.x += (desired_position.x - position.x) * t;
		position.y += (desired_position.y - position.y) * t;
		position.z += (desired_position.z - position.z) * t;
		SetPosition(position);
	}

	// 引く側だけは遅延させず、跳躍中も主人公の足元を画面に残す.
	if (airborne_framing && !FitsSubjects(GetPosition(), look_pos, m_PlayerPosition, m_BossPosition,
		m_PlayerHeight, m_BossHeight, m_FovY, m_Aspect, m_NearClip, m_FarClip)) { SetPosition(desired_position); }
	if (!airborne_framing && m_PlayerHeight > 0.0f && m_BossHeight > 0.0f) {
		DirectX::XMFLOAT3 eye{};
		if (FitSubjectsAlongView(GetPosition(), look_pos, m_PlayerPosition, m_BossPosition,
			m_PlayerHeight, m_BossHeight, m_FovY, m_Aspect, m_NearClip, m_FarClip, eye)) { SetPosition(eye); }
	}
	SetLook(look_pos);

	UpdateViewProjection();
}

// 比較用の構図を更新.
void LockOnCamera::UpdateFramingCompare()
{
	// 入力が壊れているフレームは行列も状態も進めない.
	const DirectX::XMFLOAT3 look_pos{
		m_BossPosition.x + m_LookOffset.x,
		m_BossPosition.y + m_LookOffset.y,
		m_BossPosition.z + m_LookOffset.z };
	const bool valid_input =
		IsFinitePosition(m_PlayerPosition) &&
		IsFinitePosition(m_BossPosition) &&
		IsFinitePosition(m_LookOffset) &&
		IsFinitePosition(look_pos) &&
		std::isfinite(m_Distance) && m_Distance > 0.0f &&
		std::isfinite(m_Height) &&
		std::isfinite(m_FollowSpeed) && m_FollowSpeed >= 0.0f &&
		std::isfinite(m_FovY) && m_FovY > 0.00002f && m_FovY < DirectX::XM_PI &&
		std::isfinite(m_Aspect) && m_Aspect > 0.00001f &&
		std::isfinite(m_NearClip) && m_NearClip > 0.0f &&
		std::isfinite(m_FarClip) && m_FarClip - m_NearClip > 0.00001f;
	if (valid_input == false) { return; }
	// DirectXMathの事前条件に加え、生成後のオーバーフローも除く.
	const DirectX::XMMATRIX projection = DirectX::XMMatrixPerspectiveFovLH(m_FovY, m_Aspect, m_NearClip, m_FarClip);
	if (DirectX::XMMatrixIsNaN(projection) || DirectX::XMMatrixIsInfinite(projection)) { return; }

	const float to_boss_x = m_BossPosition.x - m_PlayerPosition.x;
	const float to_boss_z = m_BossPosition.z - m_PlayerPosition.z;
	const float separation_sq = to_boss_x * to_boss_x + to_boss_z * to_boss_z;
	if (!std::isfinite(separation_sq)) { return; }

	// 既存と同じく、同位置では直前の向きを維持する.
	float dir_x = m_LastDirection.x;
	float dir_z = m_LastDirection.y;
	if (!std::isfinite(dir_x) || !std::isfinite(dir_z)) { return; }
	if (separation_sq > MIN_SEPARATION_SQ) {
		const float length = std::sqrt(separation_sq);
		dir_x = to_boss_x / length;
		dir_z = to_boss_z / length;
		if (!std::isfinite(dir_x) || !std::isfinite(dir_z)) { return; }
	}

	const auto measure_gap = [&](float Angle, float& Gap) noexcept {
		return ComputeRootGap(
			m_PlayerPosition, m_BossPosition, look_pos,
			dir_x, dir_z, m_Distance, m_Height, Angle,
			m_FovY, m_Aspect, m_NearClip, m_FarClip, Gap);
	};

	// 目標角は今の座標で測る. 帯の外なら0〜80度を昇順で探す.
	float target_angle = m_CompareTargetAngle;
	float current_angle = m_CompareAngle;
	float target_gap = 0.0f;
	const bool target_valid = measure_gap(target_angle, target_gap);
	const bool need_search = separation_sq > MIN_SEPARATION_SQ &&
		(target_valid == false || target_gap < COMPARE_GAP_MIN || target_gap > COMPARE_GAP_MAX);
	if (need_search) {
		bool found = false;
		bool reached = false;
		float best_gap = 0.0f;
		float best_angle = target_angle;
		for (int i = 0; i <= COMPARE_STEP_COUNT; ++i) {
			const float angle = DirectX::XMConvertToRadians(static_cast<float>(i) * COMPARE_STEP_DEG);
			float gap = 0.0f;
			if (measure_gap(angle, gap) == false) { continue; }

			if (gap >= COMPARE_GAP_TARGET) {
				target_angle = angle;
				found = true;
				reached = true;
				break;
			}
			if (found == false || gap > best_gap) {
				best_gap = gap;
				best_angle = angle;
				found = true;
			}
		}
		// 0.14へ届かない場合は最も広い有効候補. 同値は小さい角を残す.
		if (found && reached == false) { target_angle = best_angle; }
	}

	const float delta_time = GetCompareDeltaTime();
	if (delta_time > 0.0f) {
		const float difference = target_angle - current_angle;
		const float exponential_step = difference * (1.0f - std::exp(-COMPARE_SMOOTH_RATE * delta_time));
		const float max_step = DirectX::XMConvertToRadians(COMPARE_MAX_TURN_DEG) * delta_time;
		float step = exponential_step;
		if (step > max_step) { step = max_step; }
		if (step < -max_step) { step = -max_step; }
		current_angle += step;
	}

	DirectX::XMFLOAT3 desired_position = OrbitEye(m_PlayerPosition, dir_x, dir_z, m_Distance, m_Height, current_angle);
	if (!IsFinitePosition(desired_position)) {
		// 周回後の位置が壊れたら通常の後方位置へ戻す.
		desired_position = OrbitEye(m_PlayerPosition, dir_x, dir_z, m_Distance, m_Height, 0.0f);
	}
	if (!IsFinitePosition(desired_position)) { return; }

	DirectX::XMFLOAT3 position = desired_position;
	if (m_IsInitialized) {
		const float t = 1.0f - std::exp(-m_FollowSpeed * delta_time);
		position = GetPosition();
		position.x += (desired_position.x - position.x) * t;
		position.y += (desired_position.y - position.y) * t;
		position.z += (desired_position.z - position.z) * t;
	}
	// 注視点と重なる場合は、前の有効な構図を保つ.
	if (!IsValidView(position, look_pos)) { return; }
	SetPosition(position);
	m_IsInitialized = true;
	m_LastDirection = { dir_x, dir_z };
	m_CompareAngle = current_angle;
	m_CompareTargetAngle = target_angle;

	// 注視点は今まで通りBoss(オフセット込み).
	SetLook(look_pos);

	UpdateViewProjection();
}
