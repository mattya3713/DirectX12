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
		if (!std::isfinite(DeltaTime) || DeltaTime < 0.0f || DeltaTime > MAX_FRAME_DELTA)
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

		if (IsPressed) { m_RemainingTime = INPUT_BUFFER_SECONDS; }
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
	static constexpr float MAX_FRAME_DELTA      = 0.25f; // 受付可能な1フレームの最大時間(秒).
	static constexpr float INPUT_BUFFER_SECONDS = 0.12f; // 先行入力を保持する時間(秒).

	float m_RemainingTime; // 保留の残り時間(秒).
};
