#include "Time.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include <Windows.h>
#include <thread>
#include <cmath>

constexpr float TAEGET_FPS = 60.0f;//目標フレーム.

namespace
{
void CloseFrameWaitTimer(void* p_timer) noexcept
{
    if (p_timer != nullptr) { ::CloseHandle(p_timer); }
}
}

thread_local float GameTime::s_DeltaScale = 1.0f;

// スコープ内の時間倍率を適用.
GameTime::ScopedDeltaScale::ScopedDeltaScale(float Scale) noexcept
	: m_PreviousScale	{ GameTime::s_DeltaScale }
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

GameTime::GameTime()
    : m_PreviousTime    {}
    , m_NextFrameTime   {}
    , m_TargetFrameTime {}
    , m_DeltaTime       {}
    , m_IsPaused        {}
    , m_FrameWaitTimer  { ::CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE), &CloseFrameWaitTimer }
{
    m_TargetFrameTime   = 1.0f / TAEGET_FPS; // 目標フレームを計算.
    m_PreviousTime      = std::chrono::high_resolution_clock::now();//初期を取得.
    const auto frame_interval = std::chrono::duration_cast<std::chrono::high_resolution_clock::duration>(std::chrono::duration<float>(m_TargetFrameTime));
    m_NextFrameTime = m_PreviousTime + frame_interval;
}

GameTime::~GameTime()
{
}

// フレーム間の経過時間を更新.
void GameTime::Update()
{
    // インスタンスを取得.
    GameTime* pI = ServiceLocator::Get<GameTime>();

    // 現在の時間を取得.
    auto currentTime = std::chrono::high_resolution_clock::now();

    // 前回からの経過時間を計算.
    std::chrono::duration<float> elapsed = currentTime - pI->m_PreviousTime;

    // 経過時間を秒単位で保持.
    pI->m_DeltaTime = elapsed.count();

    // 時間スケールの期限切れで通常速度へ戻す.
    if (pI->m_TimeScaleRemaining > 0.0f) {
        float duration_delta = pI->m_DeltaTime;
#if _DEBUG
        if (pI->m_DebugFixedTimeScaleDuration && pI->m_DebugFixedDeltaTime > 0.0f) {
            duration_delta = pI->m_DebugFixedDeltaTime;
        }
#endif
        pI->m_TimeScaleRemaining -= duration_delta;
        if (pI->m_TimeScaleRemaining <= 0.0f) {
            pI->m_TimeScaleRemaining = 0.0f;
            pI->m_TimeScale          = 1.0f;
        }
    }

    // 次のフレームのために更新.
    pI->m_PreviousTime = currentTime;
}

// FPSを維持するための処理.
void GameTime::MaintainFPS()
{
    // インスタンスを取得.
    GameTime* pI = ServiceLocator::Get<GameTime>();

    // 待機の遅れを毎フレーム積み上げない.
    const auto frame_interval = std::chrono::duration_cast<std::chrono::high_resolution_clock::duration>(std::chrono::duration<float>(pI->m_TargetFrameTime));
    const auto deadline = pI->m_NextFrameTime;
    const auto now = std::chrono::high_resolution_clock::now();
    if (now >= deadline) {
        // 大きく遅れた場合は予定を立て直し、連続更新を避ける.
        if (now - deadline >= frame_interval) {
            pI->m_NextFrameTime = now + frame_interval;
        } else {
            pI->m_NextFrameTime += frame_interval;
        }
        return;
    }

    pI->m_NextFrameTime += frame_interval;

    static bool s_wait_unavailable_logged = false;

    if (pI->m_FrameWaitTimer.get() != nullptr) {
        const std::chrono::duration<float> remaining = deadline - now;
        // 負数は相対時間・単位は100nsのため切り上げ.
        LARGE_INTEGER due{};
        due.QuadPart = -static_cast<LONGLONG>(std::ceil(static_cast<double>(remaining.count()) * 10000000.0));
        if (due.QuadPart == 0) { due.QuadPart = -1; }

        void* p_timer = pI->m_FrameWaitTimer.get();
        if (::SetWaitableTimer(p_timer, &due, 0, nullptr, nullptr, FALSE) != FALSE) {
            if (::WaitForSingleObject(p_timer, INFINITE) == WAIT_OBJECT_0) {
                const auto wait_now = std::chrono::high_resolution_clock::now();
                if (wait_now >= pI->m_NextFrameTime) {
                    pI->m_NextFrameTime = wait_now + frame_interval;
                }
                return;
            }
        }
        pI->m_FrameWaitTimer.reset();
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
    if (fallback_now >= pI->m_NextFrameTime) {
        pI->m_NextFrameTime = fallback_now + frame_interval;
    }
}

// デルタタイムを取得.
const float GameTime::GetDeltaTime()
{
    // 時間スケールを乗算して返す(ヒットストップ/スローモーション等の演出用).
    // MaintainFPSによるフレームペーシングは実時間側で行われるため干渉しない.
    GameTime* pI = ServiceLocator::Get<GameTime>();
#if _DEBUG
    if (pI->m_DebugFixedDeltaTime > 0.0f) { return pI->m_DebugFixedDeltaTime * pI->m_TimeScale * s_DeltaScale; }
#endif
    return pI->m_DeltaTime * pI->m_TimeScale * s_DeltaScale;
}

const float GameTime::GetUnscaledDeltaTime()
{
    GameTime* p_time = ServiceLocator::Get<GameTime>();
#if _DEBUG
    if (p_time->m_DebugFixedDeltaTime > 0.0f) { return p_time->m_DebugFixedDeltaTime; }
#endif
    return p_time->m_DeltaTime;
}

#if _DEBUG
void GameTime::SetDebugFixedDeltaTime(float Seconds, bool FixTimeScaleDuration)
{
    if (GameTime* p_time = ServiceLocator::Get<GameTime>()) {
        p_time->m_DebugFixedDeltaTime = std::isfinite(Seconds) && Seconds > 0.0f ? Seconds : 0.0f;
        p_time->m_DebugFixedTimeScaleDuration = p_time->m_DebugFixedDeltaTime > 0.0f && FixTimeScaleDuration;
    }
}

float GameTime::GetDebugTimeScaleRemaining()
{
    GameTime* p_time = ServiceLocator::Get<GameTime>();
    return p_time ? p_time->m_TimeScaleRemaining : 0.0f;
}
#endif

// 一時的な時間スケールを設定する.
void GameTime::SetTimeScale(const float Scale, const float Duration)
{
    GameTime* pI = ServiceLocator::Get<GameTime>();

    if (Scale > 0.0f) { pI->m_TimeScale = Scale; }
    pI->m_TimeScaleRemaining = (Duration > 0.0f) ? Duration : 0.0f;
    if (pI->m_TimeScaleRemaining <= 0.0f) { pI->m_TimeScale = 1.0f; }
}

// 現在の時間スケールを取得する.
const float GameTime::GetTimeScale()
{
    return ServiceLocator::Get<GameTime>()->m_TimeScale;
}

// 一時停止状態を設定する.
void GameTime::SetPaused(const bool IsPaused)
{
    ServiceLocator::Get<GameTime>()->m_IsPaused = IsPaused;
}

// 一時停止中かを取得する.
const bool GameTime::IsPaused()
{
    return ServiceLocator::Get<GameTime>()->m_IsPaused;
}
