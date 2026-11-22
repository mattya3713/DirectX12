#pragma once

#include <DirectXMath.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : ダメージ処理へ渡す被弾情報.
**********************************************************************************/

struct HitEvent
{
	float AttackAmount = 0.0f;               // 相手の攻撃力.
	DirectX::XMFLOAT3 ContactPoint = {};     // ワールド座標の接触点.
	DirectX::XMFLOAT3 Normal = {};           // 被弾側から相手への法線.
	DirectX::XMFLOAT3 AttackOrigin = {};     // 攻撃元のワールド位置.
};
