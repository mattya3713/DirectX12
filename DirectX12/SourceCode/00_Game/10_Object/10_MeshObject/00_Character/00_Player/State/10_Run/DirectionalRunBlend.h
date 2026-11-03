#pragma once

#include <array>
#include <cmath>

namespace DirectionalRunBlend {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 移動方向に対応する走行モーションの合成結果.
	**********************************************************************************/
	struct Sample final
	{
		int   First;          // 合成元の方向.
		int   Second;         // 合成先の方向.
		float Weight;         // 合成先の重み.
		float ReferenceSpeed; // 合成後の基準速度.
	};

	inline Sample Evaluate(float Angle) noexcept
	{
		constexpr float half_pi = 1.57079632679f;
		// 位相同期後の接地足速度。前・右・後・左の順。
		constexpr std::array<float, 4> speeds{ 5.0f, 2.5f, 2.3f, 3.8f };
		if (!std::isfinite(Angle)) { return { 0, 1, 0.0f, speeds[0] }; }
		float angle = std::fmod(Angle, half_pi * 4.0f);
		if (angle < 0.0f) { angle += half_pi * 4.0f; }
		const int first = static_cast<int>(angle / half_pi) % 4;
		const int second = (first + 1) % 4;
		const float local_angle = angle - static_cast<float>(first) * half_pi;
		const float sine = std::sin(local_angle);
		const float cosine = std::cos(local_angle);
		const float denominator = speeds[second] * cosine + speeds[first] * sine;
		return { first, second, speeds[first] * sine / denominator,
			speeds[first] * speeds[second] / denominator };
	}
}
