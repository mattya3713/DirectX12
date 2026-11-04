#pragma once

#include <cmath>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/10/16.
* @brief     : コンボ用の先行入力バッファ(1件のみ保持).
**********************************************************************************/

class ComboInputBuffer final
{
public:
	ComboInputBuffer() noexcept
		: m_RemainingTime	{ 0.0f }
	{
	}
	~ComboInputBuffer() noexcept = default;

	/**********************************************************
	* @brief      : 先行入力の保留時間を更新.
	* @param[in]  : DeltaTime ゲーム時間の経過秒.
	* @param[in]  : IsPressed 今フレームに押されたか.
	**********************************************************/
	void Update(float DeltaTime, bool IsPressed) noexcept
	{
		if (!std::isfinite(DeltaTime) || DeltaTime < 0.0f || DeltaTime > 0.25f)
		{
			m_RemainingTime = 0.0f;
			return;
		}

		// ヒットストップ中(0)は経過させない.
		if (DeltaTime > 0.0f && m_RemainingTime > 0.0f)
		{
			m_RemainingTime -= DeltaTime;
			if (m_RemainingTime <= 0.0f) { m_RemainingTime = 0.0f; }
		}

		if (IsPressed) { m_RemainingTime = 0.12f; }
	}

	// 保留があれば1度だけtrueを返して破棄する.
	bool Consume() noexcept
	{
		if (m_RemainingTime <= 0.0f) { return false; }
		m_RemainingTime = 0.0f;
		return true;
	}

	void Clear() noexcept { m_RemainingTime = 0.0f; }

private:
	float m_RemainingTime; // 保留の残り時間(秒).
};
