#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <DirectXMath.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/10/21.
* @brief     : 撃破演出用の斬撃リボン.
**********************************************************************************/

class SlashRibbon final
{
public:
	static constexpr int RIBBON_SEGMENT_COUNT = 12;

public:
	SlashRibbon() noexcept
		: m_Center       { 0.0f, 0.0f, 0.0f }
		, m_MotionStart  {}
		, m_MotionTarget {}
		, m_Right        { 1.0f, 0.0f, 0.0f }
		, m_Up           { 0.0f, 1.0f, 0.0f }
		, m_Color        { 1.0f, 1.0f, 1.0f, 1.0f }
		, m_Radius       { 0.0f }
		, m_Width        { 0.0f }
		, m_MaxLifeTime  { 0.0f }
		, m_RemainingLife{ 0.0f }
		, m_IsActive     { false }
		, m_IsMoving     { false }
	{
	}

	/**********************************************************
	* @brief     : 斬撃リボンを開始する.
	* @param[in] : Center      中心位置.
	* @param[in] : Normal      平面の法線.
	* @param[in] : RollRadians 回転角(ラジアン).
	* @param[in] : Radius      半径.
	* @param[in] : Width       幅.
	* @param[in] : Color       色.
	* @param[in] : Lifetime    寿命(秒).
	* @return    : bool        開始できた場合はtrue.
	**********************************************************/
	bool Start(const DirectX::XMFLOAT3& Center, const DirectX::XMFLOAT3& Normal, float RollRadians,
		float Radius, float Width, const DirectX::XMFLOAT4& Color, float Lifetime) noexcept
	{
		m_IsActive = false;
		m_IsMoving = false;
		m_RemainingLife = 0.0f;

		if (!IsFinite3(Center) || !IsFinite3(Normal) || !IsFinite4(Color)) { return false; }
		if (!std::isfinite(RollRadians)) { return false; }
		if (!std::isfinite(Radius) || !(Radius > 0.0f)) { return false; }
		if (!std::isfinite(Width) || !(Width > 0.0f) || !(Width < Radius)) { return false; }
		if (!std::isfinite(Lifetime) || !(Lifetime > 0.0f)) { return false; }

		const float normal_length_sq = Normal.x * Normal.x + Normal.y * Normal.y + Normal.z * Normal.z;
		if (!std::isfinite(normal_length_sq) || !(normal_length_sq > 1.0e-12f)) { return false; }
		const float normal_length = std::sqrt(normal_length_sq);
		if (!std::isfinite(normal_length) || !(normal_length > 0.0f)) { return false; }
		const DirectX::XMFLOAT3 unit_normal = {
			Normal.x / normal_length,
			Normal.y / normal_length,
			Normal.z / normal_length
		};

		// 法線がワールド上方向と平行な時は別の基準軸へ逃がす.
		const DirectX::XMFLOAT3 reference = (std::fabs(unit_normal.y) > 0.99f)
			? DirectX::XMFLOAT3{ 0.0f, 0.0f, 1.0f }
			: DirectX::XMFLOAT3{ 0.0f, 1.0f, 0.0f };
		DirectX::XMFLOAT3 right = Cross(reference, unit_normal);
		const float right_length = Length(right);
		if (!std::isfinite(right_length) || !(right_length > 1.0e-6f)) { return false; }
		right = Scale(right, 1.0f / right_length);

		DirectX::XMFLOAT3 up = Cross(unit_normal, right);
		const float up_length = Length(up);
		if (!std::isfinite(up_length) || !(up_length > 1.0e-6f)) { return false; }
		up = Scale(up, 1.0f / up_length);

		const float roll_cos = std::cos(RollRadians);
		const float roll_sin = std::sin(RollRadians);
		if (!std::isfinite(roll_cos) || !std::isfinite(roll_sin)) { return false; }

		m_Right = {
			right.x * roll_cos + up.x * roll_sin,
			right.y * roll_cos + up.y * roll_sin,
			right.z * roll_cos + up.z * roll_sin
		};
		m_Up = {
			up.x * roll_cos - right.x * roll_sin,
			up.y * roll_cos - right.y * roll_sin,
			up.z * roll_cos - right.z * roll_sin
		};

		// 中心±外周がfloatの範囲を超えないこと.
		const float extent = Radius + Width;
		if (!std::isfinite(extent) ||
			!std::isfinite(Center.x + extent) || !std::isfinite(Center.y + extent) || !std::isfinite(Center.z + extent) ||
			!std::isfinite(Center.x - extent) || !std::isfinite(Center.y - extent) || !std::isfinite(Center.z - extent)) {
			return false;
		}

		m_Center = Center;
		m_Radius = Radius;
		m_Width = Width;
		m_Color = Color;
		m_MaxLifeTime = Lifetime;
		m_RemainingLife = Lifetime;
		m_IsActive = true;
		for (int segment = 0; segment < RIBBON_SEGMENT_COUNT; ++segment) {
			DirectX::XMFLOAT3 positions[4]{};
			DirectX::XMFLOAT4 colors[4]{};
			if (!WriteSegment(segment, positions, colors)) {
				m_IsActive = false;
				m_RemainingLife = 0.0f;
				return false;
			}
		}
		return true;
	}

	/**********************************************************
	* @brief     : 移動する斬撃リボンを開始する.
	* @param[in] : StartPosition 開始位置.
	* @param[in] : Target        終了位置.
	* @param[in] : Radius        半径.
	* @param[in] : Width         幅.
	* @param[in] : Color         色.
	* @param[in] : Lifetime      寿命(秒).
	* @return    : bool          開始できた場合はtrue.
	**********************************************************/
	bool StartMoving(const DirectX::XMFLOAT3& StartPosition, const DirectX::XMFLOAT3& Target,
		float Radius, float Width, const DirectX::XMFLOAT4& Color, float Lifetime) noexcept
	{
		m_IsActive = false;
		m_IsMoving = false;
		m_RemainingLife = 0.0f;
		if (!IsFinite3(StartPosition) || !IsFinite3(Target)) { return false; }

		constexpr double FLOAT_LIMIT{ (std::numeric_limits<float>::max)() };
		const double extent = static_cast<double>(Radius) + static_cast<double>(Width);
		if (!std::isfinite(extent) || !(extent > 0.0) || extent > FLOAT_LIMIT) { return false; }
		const auto has_extent = [&](const DirectX::XMFLOAT3& Position) {
			return std::fabs(static_cast<double>(Position.x)) + extent <= FLOAT_LIMIT
				&& std::fabs(static_cast<double>(Position.y)) + extent <= FLOAT_LIMIT
				&& std::fabs(static_cast<double>(Position.z)) + extent <= FLOAT_LIMIT;
		};
		if (!has_extent(StartPosition) || !has_extent(Target)) { return false; }

		const double dx = static_cast<double>(Target.x) - StartPosition.x;
		const double dy = static_cast<double>(Target.y) - StartPosition.y;
		const double dz = static_cast<double>(Target.z) - StartPosition.z;
		if (dx * dx + dy * dy + dz * dz > FLOAT_LIMIT) { return false; }
		const DirectX::XMFLOAT3 direction{ static_cast<float>(dx), static_cast<float>(dy), static_cast<float>(dz) };
		if (!Start(StartPosition, direction, 0.0f, Radius, Width, Color, Lifetime)) { return false; }

		SlashRibbon target_check;
		if (!target_check.Start(Target, direction, 0.0f, Radius, Width, Color, Lifetime)) {
			m_IsActive = false;
			m_RemainingLife = 0.0f;
			return false;
		}
		m_MotionStart = StartPosition;
		m_MotionTarget = Target;
		m_IsMoving = true;
		return true;
	}

	// 正の有限値だけで寿命と移動を進める.
	void Update(float DeltaTime) noexcept
	{
		if (!m_IsActive) { return; }
		if (!std::isfinite(DeltaTime) || !(DeltaTime > 0.0f)) { return; }

		m_RemainingLife -= DeltaTime;
		if (!(m_RemainingLife > 0.0f))
		{
			m_RemainingLife = 0.0f;
			m_IsActive = false;
		}
		if (m_IsActive && m_IsMoving) {
			const float t = std::clamp(1.0f - m_RemainingLife / m_MaxLifeTime, 0.0f, 1.0f);
			const double u = t;
			// 補間途中の桁あふれを避ける.
			m_Center = {
				static_cast<float>(static_cast<double>(m_MotionStart.x) * (1.0 - u) + static_cast<double>(m_MotionTarget.x) * u),
				static_cast<float>(static_cast<double>(m_MotionStart.y) * (1.0 - u) + static_cast<double>(m_MotionTarget.y) * u),
				static_cast<float>(static_cast<double>(m_MotionStart.z) * (1.0 - u) + static_cast<double>(m_MotionTarget.z) * u)
			};
			if (!IsFinite3(m_Center)) {
				m_IsActive = false;
				m_RemainingLife = 0.0f;
			}
		}
	}

	bool IsActive() const noexcept { return m_IsActive && m_RemainingLife > 0.0f; }

#if _DEBUG
	/**********************************************************
	* @brief      : 移動中の位置と残り寿命を取得する.
	* @param[out] : Center    現在位置.
	* @param[out] : Remaining 残り寿命(秒).
	* @return     : bool      移動中ならtrue.
	**********************************************************/
	bool TryGetMotionSample(DirectX::XMFLOAT3& Center, float& Remaining) const noexcept
	{
		if (!m_IsMoving || !IsActive()) { return false; }
		Center = m_Center;
		Remaining = m_RemainingLife;
		return true;
	}
#endif

	/**********************************************************
	* @brief      : セグメントの四隅と色を書き出す.
	* @param[in]  : Index        セグメント番号.
	* @param[out] : OutPositions 内側始点から順の四隅.
	* @param[out] : OutColors    四隅に対応する色.
	* @return     : bool         描画可能な場合はtrue.
	**********************************************************/
	bool WriteSegment(int Index, DirectX::XMFLOAT3 (&OutPositions)[4],
		DirectX::XMFLOAT4 (&OutColors)[4]) const noexcept
	{
		if (!IsActive() || Index < 0 || Index >= RIBBON_SEGMENT_COUNT) { return false; }

		constexpr float arc_start = -1.25f;
		constexpr float arc_end = 1.25f;
		constexpr float pi = 3.14159265358979f;

		const float step = (arc_end - arc_start) / static_cast<float>(RIBBON_SEGMENT_COUNT);
		const float angle0 = arc_start + step * static_cast<float>(Index);
		const float angle1 = angle0 + step;
		const float sin0 = std::sin(angle0);
		const float cos0 = std::cos(angle0);
		const float sin1 = std::sin(angle1);
		const float cos1 = std::cos(angle1);
		if (!std::isfinite(sin0) || !std::isfinite(cos0) || !std::isfinite(sin1) || !std::isfinite(cos1)) { return false; }

		const float life_ratio = std::min(1.0f, m_RemainingLife / m_MaxLifeTime);
		const float life_alpha = std::min(1.0f, life_ratio / 0.5f);
		const float inner_radius = m_Radius - m_Width * 0.5f;
		const float outer_radius = m_Radius + m_Width * 0.5f;

		const auto taper_at = [&](float Angle) {
			const float t = (Angle - arc_start) / (arc_end - arc_start);
			return std::max(0.0f, std::sin(t * pi));
		};
		const auto position_at = [&](float Sin, float Cos, float Radius) {
			return DirectX::XMFLOAT3{
				m_Center.x + m_Right.x * (Radius * Sin) + m_Up.x * (Radius * (Cos - 0.5f)),
				m_Center.y + m_Right.y * (Radius * Sin) + m_Up.y * (Radius * (Cos - 0.5f)),
				m_Center.z + m_Right.z * (Radius * Sin) + m_Up.z * (Radius * (Cos - 0.5f))
			};
		};
		const auto color_at = [&](bool IsOuter, float Taper) {
			DirectX::XMFLOAT4 color = IsOuter
				? m_Color
				: DirectX::XMFLOAT4{
					m_Color.x * 0.35f + 0.65f,
					m_Color.y * 0.35f + 0.65f,
					m_Color.z * 0.35f + 0.65f,
					m_Color.w
				};
			color.w *= life_alpha * Taper;
			return color;
		};

		OutPositions[0] = position_at(sin0, cos0, inner_radius);
		OutPositions[1] = position_at(sin0, cos0, outer_radius);
		OutPositions[2] = position_at(sin1, cos1, outer_radius);
		OutPositions[3] = position_at(sin1, cos1, inner_radius);

		OutColors[0] = color_at(false, taper_at(angle0));
		OutColors[1] = color_at(true, taper_at(angle0));
		OutColors[2] = color_at(true, taper_at(angle1));
		OutColors[3] = color_at(false, taper_at(angle1));

		for (int i = 0; i < 4; ++i) {
			if (!IsFinite3(OutPositions[i]) || !IsFinite4(OutColors[i]))
			{
				for (int j = 0; j < 4; ++j)
				{
					OutPositions[j] = { 0.0f, 0.0f, 0.0f };
					OutColors[j] = { 0.0f, 0.0f, 0.0f, 0.0f };
				}
				return false;
			}
		}

		for (int triangle = 0; triangle < 2; ++triangle) {
			const int b = triangle == 0 ? 1 : 2;
			const int c = triangle == 0 ? 2 : 3;
			const DirectX::XMFLOAT3 ab = { OutPositions[b].x - OutPositions[0].x, OutPositions[b].y - OutPositions[0].y, OutPositions[b].z - OutPositions[0].z };
			const DirectX::XMFLOAT3 ac = { OutPositions[c].x - OutPositions[0].x, OutPositions[c].y - OutPositions[0].y, OutPositions[c].z - OutPositions[0].z };
			const DirectX::XMFLOAT3 area = Cross(ab, ac);
			if (!IsFinite3(area) || (area.x == 0.0f && area.y == 0.0f && area.z == 0.0f)) { return false; }
		}
		return true;
	}

private:
	static bool IsFinite3(const DirectX::XMFLOAT3& Value) noexcept
	{
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
	}

	static bool IsFinite4(const DirectX::XMFLOAT4& Value) noexcept
	{
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z) && std::isfinite(Value.w);
	}

	/**********************************************************
	* @brief     : 外積を求める.
	* @param[in] : A 左辺のベクトル.
	* @param[in] : B 右辺のベクトル.
	* @return    : DirectX::XMFLOAT3 外積.
	**********************************************************/
	static DirectX::XMFLOAT3 Cross(const DirectX::XMFLOAT3& A, const DirectX::XMFLOAT3& B) noexcept
	{
		return {
			A.y * B.z - A.z * B.y,
			A.z * B.x - A.x * B.z,
			A.x * B.y - A.y * B.x
		};
	}

	static float Length(const DirectX::XMFLOAT3& Value) noexcept
	{
		return std::sqrt(Value.x * Value.x + Value.y * Value.y + Value.z * Value.z);
	}

	/**********************************************************
	* @brief     : ベクトルを拡大する.
	* @param[in] : Value  対象ベクトル.
	* @param[in] : Factor 倍率.
	* @return    : DirectX::XMFLOAT3 拡大後のベクトル.
	**********************************************************/
	static DirectX::XMFLOAT3 Scale(const DirectX::XMFLOAT3& Value, float Factor) noexcept
	{
		return { Value.x * Factor, Value.y * Factor, Value.z * Factor };
	}

	DirectX::XMFLOAT3 m_Center;       // 中心位置.
	DirectX::XMFLOAT3 m_MotionStart;  // 移動開始位置.
	DirectX::XMFLOAT3 m_MotionTarget; // 移動終了位置.
	DirectX::XMFLOAT3 m_Right;        // 平面の右方向.
	DirectX::XMFLOAT3 m_Up;           // 平面の上方向.
	DirectX::XMFLOAT4 m_Color;        // 色.
	float m_Radius;        // 半径.
	float m_Width;         // 幅.
	float m_MaxLifeTime;   // 寿命(秒).
	float m_RemainingLife; // 残り寿命(秒).
	bool  m_IsActive; // 有効中.
	bool  m_IsMoving; // 移動中.
};
