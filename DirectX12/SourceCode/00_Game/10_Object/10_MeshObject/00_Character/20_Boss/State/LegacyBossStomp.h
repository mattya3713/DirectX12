#pragma once

#include <algorithm>
#include <cmath>
#include <span>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossRootMotion.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : 踏みつけの移動と接地判定を計算する.
**********************************************************************************/
struct LegacyBossStomp final
{
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 踏みつけの判定時刻.
	**********************************************************************************/
	struct Window final
	{
		float Begin = 0.0f; // 判定開始時刻(秒).
		float End = 0.0f;   // 判定終了時刻(秒). 着地時の一撃では開始と同じ.
	};
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 踏みつけの接地判定に使う時刻.
	**********************************************************************************/
	struct TimeSample final
	{
		float Elapsed = 0.0f;       // 攻撃開始からの経過時間(秒).
		float FrameFraction = 0.0f; // 更新区間内の位置.
	};
	static constexpr float Space = 1.36f / 3.0f;
	static constexpr float Radius = 7.5f * Space;
	static constexpr float Height = 30.0f * Space;
	static constexpr float ForwardOffset = 10.0f * Space;
	static constexpr float AirClipSpeed = 1.5f;
	static constexpr float RiseSeconds = 0.25f;
	static constexpr float FallSeconds = 0.189f;
	static constexpr eCollisionGroup Targets = eCollisionGroup::PlayerDamage | eCollisionGroup::PlayerParry;

	/**********************************************************
	* @brief     : 空中モーションの再生時間を求める.
	* @param[in] : HorizontalSeconds 水平移動の時間(秒).
	* @param[in] : ClipSeconds       空中モーションの長さ(秒).
	* @return    : float 空中モーションの再生時間(秒).
	**********************************************************/
	static float AirDuration(float HorizontalSeconds, float ClipSeconds) noexcept
	{
		if (!std::isfinite(HorizontalSeconds) || !std::isfinite(ClipSeconds) || HorizontalSeconds <= 0.0f || ClipSeconds <= 0.0f) { return 0.0f; }
		return (std::min)(HorizontalSeconds, ClipSeconds / AirClipSpeed);
	}
	/**********************************************************
	* @brief     : 跳躍開始から接地までの時間を求める.
	* @param[in] : HorizontalSeconds 水平移動の時間(秒).
	* @param[in] : ClipSeconds       空中モーションの長さ(秒).
	* @return    : float 接地までの時間(秒).
	**********************************************************/
	static float GroundDuration(float HorizontalSeconds, float ClipSeconds) noexcept
	{
		return (std::min)(RiseSeconds + FallSeconds, AirDuration(HorizontalSeconds, ClipSeconds));
	}
	/**********************************************************
	* @brief     : 跳躍時の床からの高さを求める.
	* @param[in] : Elapsed           攻撃開始からの経過時間(秒).
	* @param[in] : Windup            跳躍開始までの時間(秒).
	* @param[in] : HorizontalSeconds 水平移動の時間(秒).
	* @param[in] : ClipSeconds       空中モーションの長さ(秒).
	* @param[in] : MaxHeight         跳躍の最大高さ.
	* @return    : float 床からの高さ.
	**********************************************************/
	static float Vertical(float Elapsed, float Windup, float HorizontalSeconds, float ClipSeconds, float MaxHeight) noexcept
	{
		const float duration{ GroundDuration(HorizontalSeconds, ClipSeconds) };
		if (!std::isfinite(Elapsed) || !std::isfinite(Windup) || !std::isfinite(MaxHeight) ||
			duration <= 0.0f || MaxHeight < 0.0f || Elapsed <= Windup || Elapsed >= Windup + duration) { return 0.0f; }
		const float local{ Elapsed - Windup };
		const float rise{ duration * (RiseSeconds / (RiseSeconds + FallSeconds)) };
		if (local < rise) { return MaxHeight * std::sin(local / rise * DirectX::XM_PIDIV2); }
		const float fall{ (local - rise) / (duration - rise) };
		return MaxHeight * (1.0f - fall * fall);
	}
	/**********************************************************
	* @brief     : 更新区間中の水平移動割合を求める.
	* @param[in] : Previous          更新前の経過時間(秒).
	* @param[in] : Current           更新後の経過時間(秒).
	* @param[in] : Windup            跳躍開始までの時間(秒).
	* @param[in] : HorizontalSeconds 水平移動の時間(秒).
	* @param[in] : ClipSeconds       空中モーションの長さ(秒).
	* @return    : float 更新区間中の移動割合.
	**********************************************************/
	static float TravelDelta(float Previous, float Current, float Windup, float HorizontalSeconds, float ClipSeconds) noexcept
	{
		const float end{ Windup + AirDuration(HorizontalSeconds, ClipSeconds) };
		return LegacyBossRootMotion::Delta((std::min)(Previous, end), (std::min)(Current, end), Windup,
			HorizontalSeconds, 1.0f, MyEasing::Type::OutQuad);
	}
	/**********************************************************
	* @brief     : 溜め動作に対応するモーション時刻を求める.
	* @param[in] : Elapsed     攻撃開始からの経過時間(秒).
	* @param[in] : Windup      跳躍開始までの時間(秒).
	* @param[in] : ClipSeconds モーションの長さ(秒).
	* @return    : float モーション内の時刻(秒).
	**********************************************************/
	static float WindupClipTime(float Elapsed, float Windup, float ClipSeconds) noexcept
	{
		if (!std::isfinite(Elapsed) || !std::isfinite(Windup) || !std::isfinite(ClipSeconds) || Windup <= 0.0f || ClipSeconds <= 0.0f) { return 0.0f; }
		constexpr float ORIGINAL_WINDUP{ 1.343f + (4.25f - 1.343f * 1.829f) / 1.5f };
		const float time{ std::clamp(Elapsed / Windup, 0.0f, 1.0f) * ORIGINAL_WINDUP };
		const float seconds{ (std::min)(time, 1.343f) * 1.829f + (std::max)(time - 1.343f, 0.0f) * 1.5f };
		return std::clamp(seconds / 4.25f, 0.0f, 1.0f) * ClipSeconds;
	}
	/**********************************************************
	* @brief      : 着地時刻を判定時刻として求める.
	* @param[in]  : Windup            跳躍開始までの時間(秒).
	* @param[in]  : HorizontalSeconds 水平移動の時間(秒).
	* @param[in]  : ClipSeconds       空中モーションの長さ(秒).
	* @param[in]  : Before            判定前の余裕時間(現在は入力検証のみ).
	* @param[in]  : After             判定後の余裕時間(現在は入力検証のみ).
	* @param[out] : Output            判定時刻の格納先.
	* @return     : bool 有効な時刻を求められた場合はtrue.
	**********************************************************/
	static bool TryWindow(float Windup, float HorizontalSeconds, float ClipSeconds, float Before, float After, Window& Output) noexcept
	{
		const float air{ AirDuration(HorizontalSeconds, ClipSeconds) };
		if (!std::isfinite(Windup) || !std::isfinite(Before) || !std::isfinite(After) ||
			Windup < 0.0f || Before < 0.0f || After < 0.0f || air <= 0.0f) { return false; }
		const float ground{ Windup + GroundDuration(HorizontalSeconds, ClipSeconds) };
		const Window result{ ground, ground };
		if (!std::isfinite(result.Begin) || !std::isfinite(result.End)) { return false; }
		Output = result;
		return true;
	}
	/**********************************************************
	* @brief      : 接地時刻をまたぐ更新で、接地判定を１回生成する.
	* @param[in]  : Previous          更新前の経過時間(秒).
	* @param[in]  : Current           更新後の経過時間(秒).
	* @param[in]  : Windup            跳躍開始までの時間(秒).
	* @param[in]  : HorizontalSeconds 水平移動の時間(秒).
	* @param[in]  : ClipSeconds       空中モーションの長さ(秒).
	* @param[in]  : Before            判定前の余裕時間(現在は入力検証のみ).
	* @param[in]  : After             判定後の余裕時間(現在は入力検証のみ).
	* @param[out] : Output            判定時刻の格納先.
	* @param[out] : Count             生成した判定時刻の数.
	* @return     : bool 入力と格納先が有効な場合はtrue.
	**********************************************************/
	static bool BuildTimeSamples(float Previous, float Current, float Windup, float HorizontalSeconds, float ClipSeconds,
		float Before, float After, std::span<TimeSample> Output, std::size_t& Count) noexcept
	{
		Count = 0;
		Window window{};
		if (!std::isfinite(Previous) || !std::isfinite(Current) || Previous < 0.0f || Current < Previous ||
			!TryWindow(Windup, HorizontalSeconds, ClipSeconds, Before, After, window)) { return false; }
		if (Current == Previous || Previous >= window.Begin || Current < window.Begin) { return true; }
		if (Output.empty()) { return false; }
		Output[Count++] = { window.Begin, std::clamp((window.Begin - Previous) / (Current - Previous), 0.0f, 1.0f) };
		return true;
	}
	/**********************************************************
	* @brief     : 指定位置の踏みつけ判定を求める.
	* @param[in] : Owner         ボスの位置.
	* @param[in] : Yaw           ボスの向き(ラジアン).
	* @param[in] : FrameFraction 更新区間内の位置.
	* @return    : CapsuleCollider::SegmentSample カプセルの軌跡の１点.
	**********************************************************/
	static CapsuleCollider::SegmentSample Segment(const DirectX::XMFLOAT3& Owner, float Yaw, float FrameFraction) noexcept
	{
		const DirectX::XMFLOAT3 center{ Owner.x + std::sin(Yaw) * ForwardOffset, Owner.y,
			Owner.z + std::cos(Yaw) * ForwardOffset };
		constexpr float HALF_AXIS{ Height * 0.5f - Radius };
		return { { center.x, center.y - HALF_AXIS, center.z }, { center.x, center.y + HALF_AXIS, center.z }, Radius, FrameFraction };
	}
};
