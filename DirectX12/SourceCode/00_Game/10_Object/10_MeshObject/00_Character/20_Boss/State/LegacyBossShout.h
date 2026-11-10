#pragma once

#include <cmath>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : 咆哮の経過時間から攻撃判定を求める.
**********************************************************************************/
struct LegacyBossShout final
{
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 咆哮の攻撃判定の形状.
	**********************************************************************************/
	struct Shape final
	{
		float Radius       = 0.0f;  // 判定の半径.
		float CenterHeight = 0.0f;  // 判定中心の高さ.
		bool  Active       = false; // 判定の有効状態.
	};
	/**********************************************************
	* @brief     : 指定時刻の攻撃判定を求める.
	* @param[in] : Elapsed  咆哮開始からの経過時間(秒).
	* @param[in] : Duration 咆哮の継続時間(秒).
	* @return    : 判定の形状と有効状態.
	**********************************************************/
	static Shape Sample(float Elapsed, float Duration) noexcept
	{
		if (!std::isfinite(Elapsed) || !std::isfinite(Duration) || Duration <= 0.0f || Elapsed < 0.0f || Elapsed >= Duration) { return {}; }
		constexpr float SPACE{ 1.36f / 3.0f };
		return { 180.0f * (Elapsed < 1.0f ? Elapsed : 1.0f) * SPACE, 1.5f * SPACE, true };
	}
};
