#pragma once

#include <algorithm>

namespace DodgeRootMotion {

	inline constexpr float Duration = 1.7f / 4.0f;
	inline constexpr float EntryBlendDuration = 0.05f;
	inline constexpr float AnimationDuration = 1.7f;
	// 旧PlayerのScale3に対する移動量を、現行のScale1.36へ合わせる.
	inline constexpr float Distance = 25.0f * (1.36f / 3.0f);

	// 回避の経過割合から移動距離の割合を求める.
	inline float Sample(float NormalizedTime) noexcept
	{
		const float t{ std::clamp(NormalizedTime, 0.0f, 1.0f) };
		const float remaining{ -2.0f * t + 2.0f };
		const float cubic{ t < 0.5f ? 4.0f * t * t * t : 1.0f - remaining * remaining * remaining * 0.5f };
		return 0.5f * t + 0.5f * cubic;
	}
}
