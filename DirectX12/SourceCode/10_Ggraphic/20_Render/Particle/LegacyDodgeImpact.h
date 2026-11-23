#pragma once

#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : 回避時の衝撃エフェクトを生成する.
**********************************************************************************/
class LegacyDodgeImpact final
{
public:
	static constexpr std::size_t SPRITE_COUNT = 21;

	LegacyDodgeImpact() noexcept
		: m_Sprites  {}
		, m_Offsets  {}
		, m_Start    {}
		, m_Target   {}
		, m_Yaw      { 0.0 }
		, m_Elapsed  { 0.0 }
		, m_Scale    { 0.0f }
		, m_IsActive { false }
	{
	}

	/**********************************************************
	* @brief         : 回避時の衝撃を開始する.
	* @param[in]     : StartPosition 開始位置.
	* @param[in]     : Target        移動先.
	* @param[in]     : EffectScale   エフェクトの大きさ.
	* @param[in,out] : RandomState 乱数の状態.
	* @return        : 開始できた場合はtrue.
	**********************************************************/
	bool Start(const DirectX::XMFLOAT3& StartPosition, const DirectX::XMFLOAT3& Target,
		float EffectScale, std::uint32_t& RandomState) noexcept
	{
		if (!ValidSpawn(StartPosition, Target, EffectScale))
		{
			Clear();
			return false;
		}
		LegacyDodgeImpact next{};
		std::uint32_t random = RandomState == 0 ? 0x6d2b79f5u : RandomState;
		next.m_Start = StartPosition;
		next.m_Target = Target;
		next.m_Scale = EffectScale;
		next.m_Yaw = std::atan2(static_cast<double>(Target.x) - StartPosition.x,
			static_cast<double>(Target.z) - StartPosition.z);
		for (std::size_t parent = 0; parent < next.m_Offsets.size(); ++parent)
		{
			next.m_Offsets[parent] = { Range(random, -1.0f, 1.0f), Range(random, -1.0f, 1.0f), Range(random, -1.0f, 1.0f) };
			for (std::size_t child = 0; child < 7; ++child)
			{
				Sprite& sprite = next.m_Sprites[parent * 7 + child];
				sprite.Birth = 75.0 + 0.01 * static_cast<double>(parent);
				if (child < 2)
				{
					sprite.Life = 20.0;
					sprite.Width = 0.8f;
					sprite.HeightFactor = 0.01f;
					sprite.Roll = Range(random, -DirectX::XM_PI, DirectX::XM_PI);
					sprite.StartColor = Rgba(255, 120, 60, 255);
					sprite.EndColor = Rgba(255, 200, 200, 0);
				}
				else if (child == 2)
				{
					sprite.Life = 20.0;
					sprite.StartColor = Rgba(255, 255, 100, 200);
					sprite.EndColor = Rgba(255, 255, 255, 0);
				}
				else
				{
					sprite.Birth += 2.0 * static_cast<double>(child - 3);
					sprite.Life = 10.0;
					sprite.Width = 0.5f;
					sprite.HeightFactor = 0.5f * Range(random, 0.056f, 0.064f);
					sprite.Roll = Range(random, -DirectX::XM_PI, DirectX::XM_PI);
					const float red = Channel(random, 215u, 255u);
					const float green = Channel(random, 120u, 200u);
					const float blue = Channel(random, 60u, 140u);
					sprite.StartColor = Rgba(red, green, blue, 200.0f);
					sprite.EndColor = Rgba(255, 255, 255, 0);
				}
			}
		}
		next.m_IsActive = true;
		*this = next;
		RandomState = random;
		return true;
	}

	// 経過時間を進める.
	void Update(float DeltaTime) noexcept
	{
		if (!m_IsActive || !std::isfinite(DeltaTime) || DeltaTime <= 0.0f)
			return;
		m_Elapsed = (std::min)(END_SECONDS, m_Elapsed + static_cast<double>(DeltaTime));
		if (m_Elapsed >= END_SECONDS)
			m_IsActive = false;
	}

	void Clear() noexcept { *this = LegacyDodgeImpact{}; }
	bool IsActive() const noexcept { return m_IsActive; }
	static bool IsGlow(std::size_t SpriteIndex) noexcept { return SpriteIndex < SPRITE_COUNT && SpriteIndex % 7 == 2; }

	/**********************************************************
	* @brief      : スプライトの頂点と色を取得する.
	* @param[in]  : SpriteIndex スプライトの番号.
	* @param[in]  : CameraRight カメラの右方向.
	* @param[in]  : CameraUp    カメラの上方向.
	* @param[out] : Corners     頂点の出力先.
	* @param[out] : Color       色の出力先.
	* @return     : 出力できた場合はtrue.
	**********************************************************/
	bool WriteQuad(std::size_t SpriteIndex, const DirectX::XMFLOAT3& CameraRight,
		const DirectX::XMFLOAT3& CameraUp, DirectX::XMFLOAT3 (&Corners)[4], DirectX::XMFLOAT4& Color) const noexcept
	{
		if (!m_IsActive || SpriteIndex >= SPRITE_COUNT)
			return false;
		const Sprite& sprite = m_Sprites[SpriteIndex];
		const double age = m_Elapsed * 120.0 - sprite.Birth;
		if (!(age > 0.0 && age < sprite.Life))
			return false;
		std::array<double, 3> right{ CameraRight.x, CameraRight.y, CameraRight.z };
		std::array<double, 3> up{ CameraUp.x, CameraUp.y, CameraUp.z };
		if (!Normalize(right) || !Normalize(up))
			return false;
		std::array<double, 3> normal = Cross(right, up);
		if (!Normalize(normal))
			return false;
		up = Cross(normal, right);
		if (!Normalize(up))
			return false;
		const double cosine = std::cos(static_cast<double>(sprite.Roll));
		const double sine = std::sin(static_cast<double>(sprite.Roll));
		const double t = std::clamp(m_Elapsed, 0.0, 1.0);
		const auto& offset = m_Offsets[SpriteIndex / 7];
		const double yaw_cosine = std::cos(m_Yaw);
		const double yaw_sine = std::sin(m_Yaw);
		const std::array<double, 3> center{
			static_cast<double>(m_Start.x) + (static_cast<double>(m_Target.x) - m_Start.x) * t +
				m_Scale * (offset.x * yaw_cosine + offset.z * yaw_sine),
			static_cast<double>(m_Start.y) + (static_cast<double>(m_Target.y) - m_Start.y) * t + m_Scale * static_cast<double>(offset.y),
			static_cast<double>(m_Start.z) + (static_cast<double>(m_Target.z) - m_Start.z) * t +
				m_Scale * (-offset.x * yaw_sine + offset.z * yaw_cosine) };
		const bool glow = IsGlow(SpriteIndex);
		const double width = (glow ? 0.25 * age : static_cast<double>(sprite.Width)) * m_Scale;
		const double height = (glow ? 0.25 * age : static_cast<double>(sprite.HeightFactor) * age * age) * m_Scale;
		DirectX::XMFLOAT3 corners[4]{};
		for (std::size_t corner = 0; corner < 4; ++corner)
		{
			const double x = (corner == 0 || corner == 3 ? -0.5 : 0.5) * width;
			const double y = (corner < 2 ? 0.5 : -0.5) * height;
			std::array<double, 3> point{};
			for (std::size_t axis = 0; axis < point.size(); ++axis)
			{
				point[axis] = center[axis] + (right[axis] * cosine + up[axis] * sine) * x +
					(up[axis] * cosine - right[axis] * sine) * y;
				if (!std::isfinite(point[axis]) || std::abs(point[axis]) > (std::numeric_limits<float>::max)())
					return false;
			}
			corners[corner] = { static_cast<float>(point[0]), static_cast<float>(point[1]), static_cast<float>(point[2]) };
		}
		const std::size_t child = SpriteIndex % 7;
		const double eased = child < 2 ? Ease(age / sprite.Life, -30.0, 30.0) :
			Ease(age / sprite.Life, 0.0, glow ? 10.0 : 20.0);
		const DirectX::XMFLOAT4 color{
			Lerp(sprite.StartColor.x, sprite.EndColor.x, eased), Lerp(sprite.StartColor.y, sprite.EndColor.y, eased),
			Lerp(sprite.StartColor.z, sprite.EndColor.z, eased), Lerp(sprite.StartColor.w, sprite.EndColor.w, eased) };
		if (!std::isfinite(color.x) || !std::isfinite(color.y) || !std::isfinite(color.z) || !std::isfinite(color.w))
			return false;
		for (std::size_t corner = 0; corner < 4; ++corner)
			Corners[corner] = corners[corner];
		Color = color;
		return true;
	}

private:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 衝撃を構成するスプライトの設定.
	**********************************************************************************/
	struct Sprite
	{
		double Birth = 0.0;        // 発生時刻(120fps基準).
		double Life = 0.0;         // 寿命(120fps基準).
		float Width = 0.0f;        // 幅.
		float HeightFactor = 0.0f; // 高さの変化量.
		float Roll = 0.0f;         // 回転角(ラジアン).
		DirectX::XMFLOAT4 StartColor{}; // 開始色.
		DirectX::XMFLOAT4 EndColor{};   // 終了色.
	};
	static constexpr double END_SECONDS = 95.02 / 120.0;
	static constexpr double RADIANS_PER_DEGREE = 3.14159265358979323846 / 180.0;

	// 位置の各成分が有限か確認する.
	static bool Finite(const DirectX::XMFLOAT3& Value) noexcept
	{
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
	}
	/**********************************************************
	* @brief     : 衝撃の発生条件を確認する.
	* @param[in] : StartPosition 開始位置.
	* @param[in] : Target        移動先.
	* @param[in] : Scale         大きさ.
	* @return    : 発生可能ならtrue.
	**********************************************************/
	static bool ValidSpawn(const DirectX::XMFLOAT3& StartPosition, const DirectX::XMFLOAT3& Target, float Scale) noexcept
	{
		if (!Finite(StartPosition) || !Finite(Target) || !std::isfinite(Scale) || Scale <= 0.0f ||
			(StartPosition.x == Target.x && StartPosition.z == Target.z))
			return false;
		const double extent = static_cast<double>(Scale) * 8.0;
		constexpr double FLOAT_LIMIT{ (std::numeric_limits<float>::max)() };
		const std::array<double, 3> start{ StartPosition.x, StartPosition.y, StartPosition.z };
		const std::array<double, 3> target{ Target.x, Target.y, Target.z };
		for (std::size_t axis = 0; axis < start.size(); ++axis)
		{
			if ((std::max)(std::abs(start[axis]), std::abs(target[axis])) + extent >= FLOAT_LIMIT)
				return false;
		}
		return true;
	}
	// 乱数の状態を更新し、次の値を返す.
	static std::uint32_t NextRandom(std::uint32_t& State) noexcept
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return State;
	}
	/**********************************************************
	* @brief         : 指定範囲の乱数を取得する.
	* @param[in,out] : State 乱数の状態.
	* @param[in]     : Low   下限.
	* @param[in]     : High  上限.
	* @return        : 生成した値.
	**********************************************************/
	static float Range(std::uint32_t& State, float Low, float High) noexcept
	{
		return Low + (High - Low) * (static_cast<float>(NextRandom(State) >> 8) / 16777215.0f);
	}
	/**********************************************************
	* @brief         : 色成分用の整数乱数を取得する.
	* @param[in,out] : State 乱数の状態.
	* @param[in]     : Low   下限.
	* @param[in]     : High  上限.
	* @return        : 生成した値.
	**********************************************************/
	static float Channel(std::uint32_t& State, std::uint32_t Low, std::uint32_t High) noexcept
	{
		return static_cast<float>(Low + NextRandom(State) % (High - Low + 1u));
	}
	/**********************************************************
	* @brief     : 0～255の色成分を正規化する.
	* @param[in] : R 赤.
	* @param[in] : G 緑.
	* @param[in] : B 青.
	* @param[in] : A 不透明度.
	* @return    : 正規化した色.
	**********************************************************/
	static DirectX::XMFLOAT4 Rgba(float R, float G, float B, float A) noexcept
	{
		return { R / 255.0f, G / 255.0f, B / 255.0f, A / 255.0f };
	}
	/**********************************************************
	* @brief     : 色の補間係数を求める.
	* @param[in] : T          補間位置.
	* @param[in] : StartSlope 開始時の傾き(度).
	* @param[in] : EndSlope   終了時の傾き(度).
	* @return    : 補間係数.
	**********************************************************/
	static double Ease(double T, double StartSlope, double EndSlope) noexcept
	{
		const double t = std::clamp(T, 0.0, 1.0);
		const double a0 = std::tan((45.0 + StartSlope) * RADIANS_PER_DEGREE);
		const double a1 = std::tan((45.0 + EndSlope) * RADIANS_PER_DEGREE);
		return ((a0 + a1 - 2.0) * t + 3.0 - 2.0 * a0 - a1) * t * t + a0 * t;
	}
	/**********************************************************
	* @brief     : 色成分を補間する.
	* @param[in] : Start 開始値.
	* @param[in] : End   終了値.
	* @param[in] : T     補間係数.
	* @return    : 補間結果.
	**********************************************************/
	static float Lerp(float Start, float End, double T) noexcept
	{
		return static_cast<float>(static_cast<double>(Start) + (static_cast<double>(End) - Start) * T);
	}
	// ベクトルを正規化する.
	static bool Normalize(std::array<double, 3>& Value) noexcept
	{
		const double length = std::sqrt(Value[0] * Value[0] + Value[1] * Value[1] + Value[2] * Value[2]);
		if (!std::isfinite(length) || !(length > 0.0))
			return false;
		for (double& component : Value)
			component /= length;
		return true;
	}
	/**********************************************************
	* @brief     : 3次元ベクトルの外積を求める.
	* @param[in] : A 左辺.
	* @param[in] : B 右辺.
	* @return    : 外積.
	**********************************************************/
	static std::array<double, 3> Cross(const std::array<double, 3>& A, const std::array<double, 3>& B) noexcept
	{
		return { A[1] * B[2] - A[2] * B[1], A[2] * B[0] - A[0] * B[2], A[0] * B[1] - A[1] * B[0] };
	}
private:
	std::array<Sprite, SPRITE_COUNT> m_Sprites; // スプライトの設定.
	std::array<DirectX::XMFLOAT3, 3> m_Offsets; // 発生位置のずれ.
	DirectX::XMFLOAT3 m_Start;    // 開始位置.
	DirectX::XMFLOAT3 m_Target;   // 移動先.
	double            m_Yaw;      // エフェクトの向き.
	double            m_Elapsed;  // 経過時間(秒).
	float             m_Scale;    // エフェクトの大きさ.
	bool              m_IsActive; // 再生中か.
};

static_assert(sizeof(LegacyDodgeImpact) <= 4 * 1024);
