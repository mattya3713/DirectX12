#pragma once

#include <algorithm>
#include <cmath>

#include <DirectXMath.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : ボスの跳躍と着地の状態を計算する.
**********************************************************************************/
struct LegacyBossJumpOnly final
{
	enum class Phase { Windup, Rise, Hidden, Fall, Recovery };
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : ジャンプ中の状態と表示情報.
	**********************************************************************************/
	struct Frame final
	{
		Phase Stage = Phase::Recovery; // ジャンプの段階.
		float LocalTime = 0.0f;        // 段階の経過時間(秒).
		float Height = 0.0f;           // 床からの高さ.
		bool Visible = true;           // ボスの表示状態.
		bool Warning = false;          // 着地予告の表示状態.
	};
	static constexpr float Space = 1.36f / 3.0f;
	static constexpr float Windup = 0.9f;
	static constexpr float RiseEnd = Windup + 6.0f / 120.0f;
	static constexpr float FallStart = RiseEnd + 1.6f;
	static constexpr float FallEnd = FallStart + 12.0f / 80.0f;
	// boss_jump_attack2の脚が床へ届くクリップ秒.
	static constexpr float LandingClipTime = 0.391965f;
	static constexpr float Radius = 15.0f * Space;
	static constexpr float Height = 40.0f * Space;
	static constexpr float Amount = 2.5f;

	// 経過時間からジャンプの状態を求める.
	static Frame Sample(float Elapsed) noexcept
	{
		if (!std::isfinite(Elapsed) || Elapsed < 0.0f) { return {}; }
		if (Elapsed < Windup) { return {Phase::Windup, Elapsed}; }
		if (Elapsed < RiseEnd) {
			return { Phase::Rise, Elapsed - Windup, (Elapsed - Windup) * 120.0f * Space };
		}
		if (Elapsed < FallStart) {
			return { Phase::Hidden, Elapsed - RiseEnd, 6.0f * Space, false, Elapsed >= FallStart - 0.5f };
		}
		if (Elapsed < FallEnd) {
			return { Phase::Fall, Elapsed - FallStart, std::max(0.0f, (12.0f - (Elapsed - FallStart) * 80.0f) * Space), true, true };
		}
		return { Phase::Recovery, Elapsed - FallEnd };
	}
	/**********************************************************
	* @brief     : 更新区間が着地時刻をまたぐか確認する.
	* @param[in] : Begin 更新前の経過時間(秒).
	* @param[in] : End   更新後の経過時間(秒).
	* @return    : bool 着地時刻をまたぐ場合はtrue.
	**********************************************************/
	static bool CrossesLanding(float Begin, float End) noexcept
	{
		return std::isfinite(Begin) && std::isfinite(End) && End > Begin && Begin < FallEnd && End >= FallEnd;
	}
	/**********************************************************
	* @brief     : 着地位置を求める.
	* @param[in] : Boss   ボスの位置.
	* @param[in] : Target 対象の位置.
	* @param[in] : Floor  床の高さ.
	* @return    : DirectX::XMFLOAT3 対象からボス側に離れた着地位置.
	**********************************************************/
	static DirectX::XMFLOAT3 Landing(const DirectX::XMFLOAT3& Boss, const DirectX::XMFLOAT3& Target, float Floor) noexcept
	{
		DirectX::XMFLOAT3 result{ Target.x, Floor, Target.z };
		const float dx{ Boss.x - Target.x };
		const float dz{ Boss.z - Target.z };
		const float length{ std::hypot(dx, dz) };
		if (std::isfinite(length) && length > 0.0001f) {
			result.x += dx / length * (10.0f*Space);
			result.z += dz / length * (10.0f*Space);
		}
		return result;
	}
};
