#pragma once

#include <cmath>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : レーザーの経過時間から攻撃判定を求める.
**********************************************************************************/
struct LegacyBossLaser final
{
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : レーザーの攻撃判定の形状.
	**********************************************************************************/
	struct Shape final
	{
		float Radius        = 0.0f;  // 判定の半径.
		float Height        = 0.0f;  // 判定の高さ.
		float ForwardOffset = 0.0f;  // 正面方向のオフセット.
		bool  Active        = false; // 判定の有効状態.
	};

	/**********************************************************
	* @brief     : 指定時刻の攻撃判定を求める.
	* @param[in] : FireElapsed       発射開始からの経過時間(秒).
	* @param[in] : FireDuration      発射時間(秒).
	* @param[in] : IncludeBoundaries 発射の開始・終了時刻を含めるか.
	* @return    : 判定の形状と有効状態.
	**********************************************************/
	static Shape Sample(float FireElapsed, float FireDuration, bool IncludeBoundaries = false) noexcept
	{
		Shape shape{};
		if (!std::isfinite(FireElapsed) || !std::isfinite(FireDuration) || FireDuration <= 0.0f ||
			FireElapsed < 0.0f || FireElapsed > FireDuration ||
			(!IncludeBoundaries && (FireElapsed == 0.0f || FireElapsed == FireDuration))) { return shape; }
		constexpr float SPACE{ 1.36f / 3.0f };
		const float progress{ FireElapsed / FireDuration };
		shape.Radius = 5.0f * progress * SPACE;
		shape.Height = 40.0f * SPACE;
		// 旧モデルの正面は-Z、現行のゲーム座標では+Z.
		shape.ForwardOffset = (150.0f * progress - 35.0f) * SPACE;
		shape.Active = true;
		return shape;
	}
};
