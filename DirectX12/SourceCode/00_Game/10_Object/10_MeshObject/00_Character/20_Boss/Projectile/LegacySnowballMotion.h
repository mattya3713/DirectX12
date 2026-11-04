#pragma once

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : 雪玉の軌道と表示を計算する.
**********************************************************************************/
struct LegacySnowballMotion final
{
	static constexpr float Space = 1.36f / 3.0f;
	static constexpr float FlightSeconds = 1.5f; // 飛翔時間(秒).
	static constexpr float ReturnSeconds = 1.0f; // 反射後の帰還時間(秒).
	static constexpr float FadeSeconds = 2.0f; // 消失までの時間(秒).
	static constexpr float SpawnHeight = 5.0f * Space;
	static constexpr float GroundHeight = 1.0f * Space;
	static constexpr float FallSpeed = 50.0f * Space; // 落下速度(単位/秒).
	static constexpr float MeshScale = 0.3f * Space;
	// nomalの原点は球の底面、モデル半径は25.
	static constexpr float Radius = 25.0f * MeshScale;
	static constexpr float Height = 2.0f * Radius;
	static constexpr float ColliderOffset = Radius;
	static constexpr float Amount = 2.0f; // 接触時のダメージ.

	// 座標が有限値か確認する.
	static bool IsFinite(const DirectX::XMFLOAT3& Value) noexcept
	{
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
	}
	/**********************************************************
	* @brief     : 放物線上の位置を求める.
	* @param[in] : Start   発射位置.
	* @param[in] : Target  目標位置.
	* @param[in] : Elapsed 発射からの経過時間(秒).
	* @return    : DirectX::XMFLOAT3 経過時間に対応する位置.
	**********************************************************/
	static DirectX::XMFLOAT3 Flight(const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& Target, float Elapsed) noexcept
	{
		const float t{ std::clamp(Elapsed / FlightSeconds, 0.0f, 1.0f) };
		const float u{ 1.0f - t };
		const DirectX::XMFLOAT3 control{
			(Start.x + Target.x) * 0.5f,
			(Start.y + Target.y) * 0.5f + 10.0f * Space,
			(Start.z + Target.z) * 0.5f
		};
		return { u * u * Start.x + 2.0f * u * t * control.x + t * t * Target.x,
			u * u * Start.y + 2.0f * u * t * control.y + t * t * Target.y,
			u * u * Start.z + 2.0f * u * t * control.z + t * t * Target.z };
	}
	/**********************************************************
	* @brief     : 戻る途中の位置を求める.
	* @param[in] : From    戻り始めの位置.
	* @param[in] : Spawn   戻り先の位置.
	* @param[in] : Elapsed 戻り始めてからの経過時間(秒).
	* @return    : DirectX::XMFLOAT3 経過時間に対応する位置.
	**********************************************************/
	static DirectX::XMFLOAT3 Return(const DirectX::XMFLOAT3& From, const DirectX::XMFLOAT3& Spawn, float Elapsed) noexcept
	{
		const float t{ std::clamp(Elapsed / ReturnSeconds, 0.0f, 1.0f) };
		return { From.x + (Spawn.x - From.x) * t, From.y + (Spawn.y - From.y) * t, From.z + (Spawn.z - From.z) * t };
	}
	// フェード開始からの不透明度を求める.
	static float Opacity(float FadeElapsed) noexcept
	{
		return 1.0f - std::clamp(FadeElapsed / FadeSeconds, 0.0f, 1.0f);
	}
};
