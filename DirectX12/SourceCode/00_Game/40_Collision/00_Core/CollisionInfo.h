#pragma once

#include <cstdint>
#include <DirectXMath.h>

class ColliderBase;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : 一方のコライダーから見た衝突結果.
**********************************************************************************/

struct CollisionInfo
{
	bool IsHit = false; // 衝突したか.

	DirectX::XMFLOAT3 Normal = {};       // 自分から相手への法線.
	float PenetrationDepth = 0.0f;       // めり込みの深さ.
	DirectX::XMFLOAT3 ContactPoint = {}; // ワールド座標の接触点.

	float AttackAmount = 0.0f;            // 相手の攻撃力.
	std::uint32_t AttackActivationId = 0; // 相手の有効化ID(重複ヒット防止).

	const ColliderBase* SelfCollider = nullptr;  // 自分のコライダー.
	const ColliderBase* OtherCollider = nullptr; // 相手のコライダー.

	std::uint32_t SelfActivationId = 0; // 自分の有効化ID.
	float FrameFraction = 1.0f; // フレーム内で最初に接触した時刻.
	float FrameFractionLower = 1.0f; // 接触を絞り込んだ区間の始点.
};
