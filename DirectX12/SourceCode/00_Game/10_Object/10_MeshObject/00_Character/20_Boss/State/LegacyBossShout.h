#pragma once

#include <cmath>

struct LegacyBossShout final
{
	struct Shape
	{
		float Radius = 0.0f;
		float CenterHeight = 0.0f;
		bool Active = false;
	};
	static Shape Sample(float Elapsed, float Duration) noexcept
	{
		if (!std::isfinite(Elapsed) || !std::isfinite(Duration) || Duration <= 0.0f || Elapsed < 0.0f || Elapsed >= Duration) { return {}; }
		constexpr float space = 1.36f / 3.0f;
		return {180.0f * (Elapsed < 1.0f ? Elapsed : 1.0f) * space, 1.5f * space, true};
	}
};
