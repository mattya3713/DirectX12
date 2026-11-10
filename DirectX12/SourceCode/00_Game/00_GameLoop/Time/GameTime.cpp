#include "GameTime.h"

#include <cmath>
#include <thread>

#include <Windows.h>

#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	constexpr float TARGET_FPS = 60.0f; // 目標FPS.

	// 高精度待機タイマーを解放.
	void CloseFrameWaitTimer(void* pTimer) noexcept
	{
		if (pTimer != nullptr) { ::CloseHandle(pTimer); }
	}
}

thread_local float GameTime::s_DeltaScale = 1.0f;

// スコープ内の時間倍率を適用.
GameTime::ScopedDeltaScale::ScopedDeltaScale(float Scale) noexcept
	: m_PreviousScale { GameTime::s_DeltaScale }
{
	const float combined_scale = m_PreviousScale * Scale;
	if (std::isfinite(Scale) && Scale > 0.0f && std::isfinite(combined_scale) && combined_scale > 0.0f) {
		GameTime::s_DeltaScale = combined_scale;
	}
}

// 適用前の時間倍率へ戻す.
GameTime::ScopedDeltaScale::~ScopedDeltaScale() noexcept
{
	GameTime::s_DeltaScale = m_PreviousScale;
}

// 初期化.
GameTime::GameTime() noexcept
	: m_PreviousTime       {}
	, m_NextFrameTime      {}
	, m_TargetFrameTime    { 0.0f }
	, m_DeltaTime          { 0.0f }
	, m_IsPaused           { false }
	, m_TimeScale          { 1.0f }
	, m_TimeScaleRemaining { 0.0f }
#if _DEBUG
	, m_DebugFixedDeltaTime           { 0.0f }
	, m_IsDebugFixedTimeScaleDuration { false }
#endif
	, m_upFrameWaitTimer   { ::CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE), &CloseFrameWaitTimer }
{
	// 初回の待機予定を実時刻から設定.
	m_TargetFrameTime   = 1.0f / TARGET_FPS;
	m_PreviousTime      = std::chrono::high_resolution_clock::now();
	const auto frame_interval = std::chrono::duration_cast<std::chrono::high_resolution_clock::duration>(std::chrono::duration<float>(m_TargetFrameTime));
	m_NextFrameTime = m_PreviousTime + frame_interval;
}

// 待機タイマーを解放.
GameTime::~GameTime() noexcept = default;

// 実時間を記録し、全体スローの残り時間を更新.
void GameTime::Update() noexcept
{
	GameTime* p_time = ServiceLocator::Get<GameTime>();

	// 実時間の経過秒を記録.
	auto current_time = std::chrono::high_resolution_clock::now();

	std::chrono::duration<float> elapsed = current_time - p_time->m_PreviousTime;

	p_time->m_DeltaTime = elapsed.count();

	// 時間スケールの期限切れで通常速度へ戻す.
	if (p_time->m_TimeScaleRemaining > 0.0f) {
		float duration_delta = p_time->m_DeltaTime;
#if _DEBUG
		if (p_time->m_IsDebugFixedTimeScaleDuration && p_time->m_DebugFixedDeltaTime > 0.0f) {
			duration_delta = p_time->m_DebugFixedDeltaTime;
		}
#endif
		p_time->m_TimeScaleRemaining -= duration_delta;
		if (p_time->m_TimeScaleRemaining <= 0.0f) {
			p_time->m_TimeScaleRemaining = 0.0f;
			p_time->m_TimeScale          = 1.0f;
		}
	}

	// 次のフレームのために更新.
	p_time->m_PreviousTime = current_time;
}

// 予定時刻まで高精度タイマーで待機.
void GameTime::MaintainFPS()
{
	GameTime* p_time = ServiceLocator::Get<GameTime>();

	// 待機の遅れを毎フレーム積み上げない.
	const auto frame_interval = std::chrono::duration_cast<std::chrono::high_resolution_clock::duration>(std::chrono::duration<float>(p_time->m_TargetFrameTime));
	const auto deadline = p_time->m_NextFrameTime;
	const auto now = std::chrono::high_resolution_clock::now();
	if (now >= deadline) {
		// 大きく遅れた場合は予定を立て直し、連続更新を避ける.
		if (now - deadline >= frame_interval) {
			p_time->m_NextFrameTime = now + frame_interval;
		} else {
			p_time->m_NextFrameTime += frame_interval;
		}
		return;
	}

	p_time->m_NextFrameTime += frame_interval;

	static bool s_wait_unavailable_logged = false;

	if (p_time->m_upFrameWaitTimer.get() != nullptr) {
		const std::chrono::duration<float> remaining = deadline - now;
		// 負数は相対時間・単位は100nsのため切り上げ.
		LARGE_INTEGER due{};
		due.QuadPart = -static_cast<LONGLONG>(std::ceil(static_cast<double>(remaining.count()) * 10000000.0));
		if (due.QuadPart == 0) { due.QuadPart = -1; }

		void* p_timer = p_time->m_upFrameWaitTimer.get();
		if (::SetWaitableTimer(p_timer, &due, 0, nullptr, nullptr, FALSE) != FALSE) {
			if (::WaitForSingleObject(p_timer, INFINITE) == WAIT_OBJECT_0) {
				const auto wait_now = std::chrono::high_resolution_clock::now();
				if (wait_now >= p_time->m_NextFrameTime) {
				    p_time->m_NextFrameTime = wait_now + frame_interval;
				}
				return;
			}
		}
		p_time->m_upFrameWaitTimer.reset();
	}

	if (!s_wait_unavailable_logged) {
		s_wait_unavailable_logged = true;
		::OutputDebugStringW(L"GameTime: high-resolution wait unavailable.\n");
	}

	const auto retry_now = std::chrono::high_resolution_clock::now();
	const auto retry_remaining = deadline - retry_now;
	if (retry_remaining.count() > 0) {
		// floatのまま渡すとsleep内部の絶対時刻で精度が落ちる.
		const auto wait_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(retry_remaining);
		if (wait_ns.count() > 0) { std::this_thread::sleep_for(wait_ns); }
	}

	const auto fallback_now = std::chrono::high_resolution_clock::now();
	if (fallback_now >= p_time->m_NextFrameTime) {
		p_time->m_NextFrameTime = fallback_now + frame_interval;
	}
}

// 全体時間倍率と期限を設定.
void GameTime::SetTimeScale(float Scale, float Duration) noexcept
{
	GameTime* p_time = ServiceLocator::Get<GameTime>();

	if (std::isfinite(Scale) && Scale > 0.0f) { p_time->m_TimeScale = Scale; }
	p_time->m_TimeScaleRemaining = (std::isfinite(Duration) && Duration > 0.0f) ? Duration : 0.0f;
	if (p_time->m_TimeScaleRemaining <= 0.0f) { p_time->m_TimeScale = 1.0f; }
}

#if _DEBUG
// 検証用の固定時間を設定.
void GameTime::SetDebugFixedDeltaTime(float Seconds, bool FixTimeScaleDuration) noexcept
{
	if (GameTime* p_time = ServiceLocator::Get<GameTime>()) {
		p_time->m_DebugFixedDeltaTime = std::isfinite(Seconds) && Seconds > 0.0f ? Seconds : 0.0f;
		p_time->m_IsDebugFixedTimeScaleDuration = p_time->m_DebugFixedDeltaTime > 0.0f && FixTimeScaleDuration;
	}
}

#endif

// 時間倍率を含む経過秒を取得.
float GameTime::GetDeltaTime() noexcept
{
	// 時間スケールを乗算して返す(ヒットストップ/スローモーション等の演出用).
	// フレーム待機は実時間側で行うため、スローを掛けない.
	GameTime* p_time = ServiceLocator::Get<GameTime>();
#if _DEBUG
	if (p_time->m_DebugFixedDeltaTime > 0.0f) { return p_time->m_DebugFixedDeltaTime * p_time->m_TimeScale * s_DeltaScale; }
#endif
	return p_time->m_DeltaTime * p_time->m_TimeScale * s_DeltaScale;
}

// 全体スローを含まない経過秒を取得.
float GameTime::GetUnscaledDeltaTime() noexcept
{
	GameTime* p_time = ServiceLocator::Get<GameTime>();
#if _DEBUG
	if (p_time->m_DebugFixedDeltaTime > 0.0f) { return p_time->m_DebugFixedDeltaTime; }
#endif
	return p_time->m_DeltaTime;
}

// 一時停止状態を取得.
bool GameTime::IsPaused() noexcept
{
	return ServiceLocator::Get<GameTime>()->m_IsPaused;
}

// 一時停止状態を設定.
void GameTime::SetPaused(bool IsPaused) noexcept
{
	ServiceLocator::Get<GameTime>()->m_IsPaused = IsPaused;
}

// 全体時間倍率を取得.
float GameTime::GetTimeScale() noexcept
{
	return ServiceLocator::Get<GameTime>()->m_TimeScale;
}

#if _DEBUG
// 検証用に全体スローの残り時間を取得.
float GameTime::GetDebugTimeScaleRemaining() noexcept
{
	GameTime* p_time = ServiceLocator::Get<GameTime>();
	return p_time ? p_time->m_TimeScaleRemaining : 0.0f;
}

#endif
