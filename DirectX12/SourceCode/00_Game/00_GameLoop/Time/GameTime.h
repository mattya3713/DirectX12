#pragma once

#include <chrono>
#include <memory>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/04.
* @brief     : フレーム時間・一時的な時間倍率とフレーム待機を管理する.
* @pattern   : Service Locator.
**********************************************************************************/
class GameTime final
{
public:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : スコープ内だけ時間倍率を掛け、終了時に元へ戻す.
	* @pattern   : Scope Guard.
	**********************************************************************************/
	class ScopedDeltaScale final
	{
	public:
		explicit ScopedDeltaScale(float Scale) noexcept;
		~ScopedDeltaScale() noexcept;

		ScopedDeltaScale(const ScopedDeltaScale&) = delete;
		ScopedDeltaScale& operator=(const ScopedDeltaScale&) = delete;
		ScopedDeltaScale(ScopedDeltaScale&&)      = delete;
		ScopedDeltaScale& operator=(ScopedDeltaScale&&) = delete;

	private:
		float m_PreviousScale; // 適用前のスレッド内時間倍率.
	};
public:
	GameTime() noexcept;
	~GameTime() noexcept;

	GameTime(const GameTime&)            = delete;
	GameTime& operator=(const GameTime&) = delete;

	static void Update() noexcept;

	// 次フレームの予定時刻まで待機.
	static void MaintainFPS();

	/**********************************************************
	* @brief     : 一時的な全体時間倍率を設定.
	* @param[in] : Scale    時間倍率. 0以下・非有限なら現在の倍率を維持.
	* @param[in] : Duration 実時間での有効秒数. 0以下・非有限なら等速へ戻す.
	**********************************************************/
	static void SetTimeScale(float Scale, float Duration) noexcept;

#if _DEBUG
	/**********************************************************
	* @brief     : 再現用の固定フレーム時間を設定.
	* @param[in] : Seconds              固定秒数. 0以下・非有限なら実時間へ戻す.
	* @param[in] : FixTimeScaleDuration スローの残り時間も固定刻みで減らすか.
	**********************************************************/
	static void SetDebugFixedDeltaTime(float Seconds, bool FixTimeScaleDuration = false) noexcept;
#endif

	// スローとスコープ内倍率を含む経過秒の設定.
	static float GetDeltaTime() noexcept;

	// スローを含まない経過秒の設定.
	static float GetUnscaledDeltaTime() noexcept;

	// 一時停止状態の設定.
	static bool IsPaused() noexcept;
	static void SetPaused(bool IsPaused) noexcept;

	// 全体時間倍率の設定.
	static float GetTimeScale() noexcept;

#if _DEBUG
	// 全体スローの残り時間の設定.
	static float GetDebugTimeScaleRemaining() noexcept;
#endif

private:
	static thread_local float s_DeltaScale; // スコープ内のスレッド別時間倍率.

	std::chrono::time_point<std::chrono::high_resolution_clock> m_PreviousTime;  // 前フレームの実時刻.
	std::chrono::time_point<std::chrono::high_resolution_clock> m_NextFrameTime; // 次フレームの予定時刻.

	float m_TargetFrameTime;    // 目標フレーム時間(秒).
	float m_DeltaTime;          // 実時間の経過秒.
	bool  m_IsPaused;           // 一時停止中か.
	float m_TimeScale;          // 全体時間倍率.
	float m_TimeScaleRemaining; // 全体時間倍率の残り秒数.
#if _DEBUG
	float m_DebugFixedDeltaTime;            // 再現用の固定経過秒. 0なら実時間.
	bool  m_IsDebugFixedTimeScaleDuration;   // スローの期限も固定刻みで進めるか.
#endif

	std::unique_ptr<void, void(*)(void*)> m_upFrameWaitTimer; // 高精度待機タイマー(所有).
};
