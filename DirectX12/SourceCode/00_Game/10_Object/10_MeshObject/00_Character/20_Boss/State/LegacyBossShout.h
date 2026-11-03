#pragma once

#include <cmath>

struct LegacyBossShout final
{
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 咆哮の攻撃判定の形状.
	**********************************************************************************/
	struct Shape final
	{
		float Radius = 0.0f;       // 判定の半径.
		float CenterHeight = 0.0f; // 判定中心の高さ.
		bool Active = false;       // 判定の有効状態.
	};
	static Shape Sample(float Elapsed, float Duration) noexcept
	{
		if (!std::isfinite(Elapsed) || !std::isfinite(Duration) || Duration <= 0.0f || Elapsed < 0.0f || Elapsed >= Duration) { return {}; }
		constexpr float space = 1.36f / 3.0f;
		return {180.0f * (Elapsed < 1.0f ? Elapsed : 1.0f) * space, 1.5f * space, true};
	}
};
