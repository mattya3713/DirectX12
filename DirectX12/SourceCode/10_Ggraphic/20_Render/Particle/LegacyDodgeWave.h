#pragma once

#include <DirectXMath.h>
#include <array>
#include <span>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : 回避時の波形エフェクトを生成する.
**********************************************************************************/
class LegacyDodgeWave final
{
public:
	static constexpr std::size_t PARENT_COUNT = 60;
	static constexpr std::size_t SECTOR_COUNT = 48;
	static constexpr std::size_t MAX_QUADS = PARENT_COUNT * 3 * SECTOR_COUNT * 2;
	static constexpr std::size_t MAX_VERTICES = MAX_QUADS * 4;

	LegacyDodgeWave() noexcept
		: m_Start    {}
		, m_Target   {}
		, m_Scale    { 0.0f }
		, m_Yaw      { 0.0f }
		, m_Elapsed  { 0.0 }
		, m_IsActive { false }
	{
	}

	/**********************************************************
	* @brief     : 回避波形の生成を開始する.
	* @param[in] : StartPosition 開始位置.
	* @param[in] : Target        移動先.
	* @param[in] : EffectScale   エフェクトの大きさ.
	* @return    : 開始できた場合はtrue.
	**********************************************************/
	bool Start(const DirectX::XMFLOAT3& StartPosition, const DirectX::XMFLOAT3& Target, float EffectScale) noexcept
	{
		Clear();
		if (!Finite(StartPosition) || !Finite(Target) || !std::isfinite(EffectScale) || EffectScale <= 0.0f)
			return false;
		const double dx = static_cast<double>(Target.x) - StartPosition.x;
		const double dz = static_cast<double>(Target.z) - StartPosition.z;
		if (dx == 0.0 && dz == 0.0)
			return false;
		const double extent = static_cast<double>(EffectScale) * 3.2 *
			(1.0 + 32.0 * std::numeric_limits<float>::epsilon());
		constexpr double FLOAT_LIMIT{ (std::numeric_limits<float>::max)() };
		const std::array<double, 3> start{ StartPosition.x, StartPosition.y, StartPosition.z };
		const std::array<double, 3> target{ Target.x, Target.y, Target.z };
		for (std::size_t axis = 0; axis < start.size(); ++axis)
		{
			if ((std::max)(std::abs(start[axis]), std::abs(target[axis])) + extent > FLOAT_LIMIT)
				return false;
		}
		m_Start = StartPosition;
		m_Target = Target;
		m_Scale = EffectScale;
		m_Yaw = static_cast<float>(std::atan2(dx, dz));
		m_IsActive = true;
		return true;
	}

	// 経過時間を進める.
	void Update(float DeltaTime) noexcept
	{
		if (!m_IsActive || !std::isfinite(DeltaTime) || DeltaTime <= 0.0f)
			return;
		m_Elapsed = (std::min)(2.5, m_Elapsed + static_cast<double>(DeltaTime));
		if (m_Elapsed * 120.0 >= 149.0)
			m_IsActive = false;
	}

	void Clear() noexcept
	{
		m_Start = {};
		m_Target = {};
		m_Scale = 0.0f;
		m_Yaw = 0.0f;
		m_Elapsed = 0.0;
		m_IsActive = false;
	}

	bool IsActive() const noexcept { return m_IsActive; }

	// 描画する四角形の数を取得する.
	std::size_t CountQuads() const noexcept
	{
		if (!m_IsActive)
			return 0;
		std::size_t count = 0;
		for (std::size_t parent = 0; parent < PARENT_COUNT; ++parent)
		{
			const double age = m_Elapsed * 120.0 - static_cast<double>(parent);
			if (age >= 0.0 && age < 90.0)
				count += 3 * SECTOR_COUNT * 2;
		}
		return count;
	}

	/**********************************************************
	* @brief      : 描画用の頂点を書き出す.
	* @param[out] : Positions 頂点位置の出力先.
	* @param[out] : Uvs       UVの出力先.
	* @param[out] : Colors    色の出力先.
	* @return     : 書き出した頂点数.
	**********************************************************/
	std::size_t WriteQuads(std::span<DirectX::XMFLOAT3> Positions,
		std::span<DirectX::XMFLOAT2> Uvs, std::span<DirectX::XMFLOAT4> Colors) const noexcept
	{
		const std::size_t required = CountQuads() * 4;
		if (required == 0 || Positions.size() < required || Uvs.size() < required || Colors.size() < required)
			return 0;
		const DirectX::XMMATRIX yaw = DirectX::XMMatrixRotationY(m_Yaw);
		DirectX::XMFLOAT3 offset{};
		DirectX::XMStoreFloat3(&offset, DirectX::XMVector3TransformNormal(
			DirectX::XMVectorSet(0.0f, 0.0f, -1.2f, 0.0f), yaw));
		const std::array<DirectX::XMFLOAT3, 3> rotations{
			DirectX::XMFLOAT3{ 90.0f, 0.0f, 0.0f },
			DirectX::XMFLOAT3{ 31.0f, -86.6f, -77.6f },
			DirectX::XMFLOAT3{ 31.0f, 86.6f, 81.5f } };
		std::array<DirectX::XMMATRIX, 3> matrices{};
		for (std::size_t i = 0; i < rotations.size(); ++i) {
			const auto& rotation = rotations[i];
			matrices[i] = DirectX::XMMatrixMultiply(
				DirectX::XMMatrixRotationRollPitchYaw(DirectX::XMConvertToRadians(rotation.x),
					DirectX::XMConvertToRadians(rotation.y), DirectX::XMConvertToRadians(rotation.z)), yaw);
		}
		std::array<double, SECTOR_COUNT + 1> cosines{}, sines{};
		for (std::size_t edge = 0; edge <= SECTOR_COUNT; ++edge) {
			const double angle = (30.0 + 120.0 * static_cast<double>(edge) / static_cast<double>(SECTOR_COUNT)) * RADIANS_PER_DEGREE;
			cosines[edge] = std::cos(angle);
			sines[edge] = std::sin(angle);
		}
		std::size_t written = 0;
		for (std::size_t parent = 0; parent < PARENT_COUNT; ++parent)
		{
			const double age = m_Elapsed * 120.0 - static_cast<double>(parent);
			if (age < 0.0 || age >= 90.0)
				continue;
			// 親の消滅後は最後の行列を子に残す。
			const auto root = RootPosition((std::min)(m_Elapsed, (static_cast<double>(parent) + 50.0) / 120.0));
			const double t = age / 90.0;
			const double easing = Ease(t, 30.0, -30.0);
			const double outer = 3.0 + easing;
			const double inner = 2.0 + 2.0 * Ease(t, 0.0, -30.0);
			const std::array<double, 3> radii{ outer, inner + (outer - inner) * (0.9 * easing), inner };
			for (const auto& matrix : matrices)
			{
				for (std::size_t sector = 0; sector < SECTOR_COUNT; ++sector)
				{
					for (std::size_t band = 0; band < 2; ++band)
					{
						for (std::size_t corner = 0; corner < 4; ++corner)
						{
							const std::size_t radial = band + (corner >= 2 ? 1 : 0);
							const std::size_t edge = sector + ((corner == 1 || corner == 2) ? 1 : 0);
							const double u = static_cast<double>(edge) / static_cast<double>(SECTOR_COUNT);
							DirectX::XMFLOAT3 local{};
							DirectX::XMStoreFloat3(&local, DirectX::XMVector3TransformNormal(
								DirectX::XMVectorSet(static_cast<float>(cosines[edge] * radii[radial]),
									static_cast<float>(sines[edge] * radii[radial]), 0.0f, 0.0f), matrix));
							const double scale = static_cast<double>(m_Scale);
							Positions[written] = {
								static_cast<float>(root[0] + scale * (static_cast<double>(offset.x) + 0.5 * local.x)),
								static_cast<float>(root[1] + scale * (static_cast<double>(offset.y) + 0.5 * local.y)),
								static_cast<float>(root[2] + scale * (static_cast<double>(offset.z) + 0.5 * local.z)) };
							Uvs[written] = { static_cast<float>(u), static_cast<float>(radial) * 0.5f };
							Colors[written] = { 1.0f, 60.0f / 255.0f, 60.0f / 255.0f, radial == 1 ? 1.0f : 0.0f };
							++written;
						}
					}
				}
			}
		}
		return written;
	}

	/**********************************************************
	* @brief      : 波形の位置と残り時間を取得する.
	* @param[out] : Center    現在位置.
	* @param[out] : Remaining 残り時間(秒).
	* @return     : 取得できた場合はtrue.
	**********************************************************/
	bool TryGetMotionSample(DirectX::XMFLOAT3& Center, float& Remaining) const noexcept
	{
		if (!m_IsActive || m_Elapsed >= 1.0)
			return false;
		const auto root = RootPosition(m_Elapsed);
		Center = { static_cast<float>(root[0]), static_cast<float>(root[1]), static_cast<float>(root[2]) };
		Remaining = static_cast<float>(1.0 - m_Elapsed);
		return true;
	}

private:
	static constexpr double RADIANS_PER_DEGREE = 3.14159265358979323846 / 180.0;

	// 座標の各成分が有限か確認する.
	static bool Finite(const DirectX::XMFLOAT3& Value) noexcept
	{
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
	}
	/**********************************************************
	* @brief     : 波形の半径を補間する.
	* @param[in] : T          補間位置.
	* @param[in] : StartSlope 開始時の傾き(度).
	* @param[in] : EndSlope   終了時の傾き(度).
	* @return    : 補間結果.
	**********************************************************/
	static double Ease(double T, double StartSlope, double EndSlope) noexcept
	{
		const double a0 = std::tan((45.0 + StartSlope) * RADIANS_PER_DEGREE);
		const double a1 = std::tan((45.0 + EndSlope) * RADIANS_PER_DEGREE);
		return ((a0 + a1 - 2.0) * T + 3.0 - 2.0 * a0 - a1) * T * T + a0 * T;
	}
	// 指定時間における波形の中心位置を取得する.
	std::array<double, 3> RootPosition(double Seconds) const noexcept
	{
		const double t = std::clamp(Seconds, 0.0, 1.0);
		return { static_cast<double>(m_Start.x) + (static_cast<double>(m_Target.x) - m_Start.x) * t,
			static_cast<double>(m_Start.y) + (static_cast<double>(m_Target.y) - m_Start.y) * t,
			static_cast<double>(m_Start.z) + (static_cast<double>(m_Target.z) - m_Start.z) * t };
	}
private:
	DirectX::XMFLOAT3 m_Start;    // 開始位置.
	DirectX::XMFLOAT3 m_Target;   // 移動先.
	float             m_Scale;    // 波形の大きさ.
	float             m_Yaw;      // 波形の向き.
	double            m_Elapsed;  // 経過時間(秒).
	bool              m_IsActive; // 再生中か.
};
