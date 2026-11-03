#pragma once

#include <DirectXMath.h>

namespace ECS {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : 位置・Y軸回転・拡大率を持つサンプルコンポーネント.
	**********************************************************************************/
	struct TransformComponent final
	{
		DirectX::XMFLOAT3 Position{ 0.0f, 0.0f, 0.0f }; // 位置.
		float RotationYDeg = 0.0f; // Y軸回転(度).
		float Scale        = 1.0f; // 拡大率.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : HPを持つサンプルコンポーネント.
	**********************************************************************************/
	struct HealthComponent final
	{
		float HP    = 1.0f; // 現在のHP.
		float MaxHP = 1.0f; // 最大HP.
	};

} // namespace ECS
