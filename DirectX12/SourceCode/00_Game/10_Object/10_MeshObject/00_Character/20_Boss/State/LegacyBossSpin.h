#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : 回転攻撃の判定区間と軌跡を計算する.
**********************************************************************************/
struct LegacyBossSpin final
{
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 回転攻撃の判定が有効な時間帯.
	**********************************************************************************/
	struct Window final
	{
		float Begin = 0.0f; // 判定開始時刻(秒).
		float End = 0.0f;   // 判定終了時刻(秒).
	};
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 回転攻撃の判定を補間する時刻.
	**********************************************************************************/
	struct TimeSample final
	{
		std::size_t WindowIndex = 0; // 判定区間の番号.
		float Elapsed = 0.0f;        // 攻撃開始からの経過時間(秒).
		float FrameFraction = 0.0f;  // 更新区間内の位置.
	};
	static constexpr float Space = 1.36f / 3.0f;
	static constexpr float Radius = 16.026f * Space;
	static constexpr float Height = 40.064f * Space;
	static constexpr eCollisionGroup Targets = eCollisionGroup::PlayerDamage | eCollisionGroup::PlayerParry;

	/**********************************************************
	* @brief     : 回転攻撃の２つの判定時間帯を求める.
	* @param[in] : Windup 攻撃開始までの時間(秒).
	* @param[in] : Active 攻撃の継続時間(秒).
	* @return    : 判定時間帯.
	**********************************************************/
	static std::array<Window, 2> Windows(float Windup, float Active) noexcept
	{
		// 旧BossSpinningState.jsonの2区間を、調整後の攻撃時間へ写す.
		return {{{Windup, Windup + Active * (0.333f / 2.778f)},
			{Windup + Active * ((3.133f - 1.574f) / 2.778f),
			 Windup + Active * ((3.333f - 1.574f) / 2.778f)}}};
	}

	/**********************************************************
	* @brief     : 更新区間に含まれる判定時刻を生成する.
	* @param[in] : Previous 更新前の経過時間(秒).
	* @param[in] : Current  更新後の経過時間(秒).
	* @param[in] : Windup   攻撃開始までの時間(秒).
	* @param[in] : Active   攻撃の継続時間(秒).
	* @param[out]: Output   生成した時刻の格納先.
	* @param[out]: Count    生成した時刻の数.
	* @return    : 入力と格納先が有効ならtrue.
	**********************************************************/
	static bool BuildTimeSamples(float Previous, float Current, float Windup, float Active,
		std::span<TimeSample> Output, std::size_t& Count) noexcept
	{
		Count = 0;
		if (!std::isfinite(Previous) || !std::isfinite(Current) || !std::isfinite(Windup) ||
			!std::isfinite(Active) || Previous < 0.0f || Current < Previous || Windup < 0.0f || Active <= 0.0f) { return false; }
		const auto windows{ Windows(Windup, Active) };
		std::array<Window, 2> spans{};
		std::array<std::size_t, 2> points{};
		const std::size_t capacity{ (std::min)(Output.size(), CapsuleCollider::MAXIMUM_TRACE_SAMPLES) };
		std::size_t total{};
		for (std::size_t index = 0; index < windows.size(); ++index)
		{
			const Window& window = windows[index];
			if (!std::isfinite(window.Begin) || !std::isfinite(window.End) || window.End <= window.Begin ||
				(index > 0 && window.Begin < windows[index - 1].End)) { return false; }
			if (Current == Previous || Current < window.Begin || Previous >= window.End) { continue; }
			const float first = (std::max)(Previous, window.Begin);
			const float last = (std::min)(Current, std::nextafter(window.End, window.Begin));
			if (last < first) { continue; }
			spans[index] = {first, last};
			points[index] = first == last ? 1u : 1u + static_cast<std::size_t>((std::min)(63.0,
				std::ceil((static_cast<double>(last) - first) * 120.0)));
			total += points[index];
		}
		while (total > capacity)
		{
			const std::size_t index = points[0] >= points[1] ? 0u : 1u;
			if (points[index] <= 2u) { return false; }
			--points[index];
			--total;
		}
		for (std::size_t index = 0; index < windows.size(); ++index)
		{
			for (std::size_t point = 0; point < points[index]; ++point)
			{
				const float u = points[index] > 1u ? static_cast<float>(point) / static_cast<float>(points[index] - 1u) : 0.0f;
				const float elapsed = std::clamp(spans[index].Begin + (spans[index].End - spans[index].Begin) * u,
					spans[index].Begin, spans[index].End);
				Output[Count++] = {index, elapsed, std::clamp((elapsed - Previous) / (Current - Previous), 0.0f, 1.0f)};
			}
		}
		return true;
	}

	/**********************************************************
	* @brief     : 指定時刻のカプセル判定を求める.
	* @param[in] : Center        判定の中心位置.
	* @param[in] : FrameFraction 更新区間内の位置.
	* @param[in] : ActivationId  判定区間の識別子.
	* @return    : カプセルの軌跡の１点.
	**********************************************************/
	static CapsuleCollider::SegmentSample Segment(const DirectX::XMFLOAT3& Center, float FrameFraction,
		std::uint32_t ActivationId) noexcept
	{
		constexpr float half_axis = Height * 0.5f - Radius;
		return {{Center.x, Center.y - half_axis, Center.z}, {Center.x, Center.y + half_axis, Center.z},
			Radius, FrameFraction, ActivationId};
	}
};
