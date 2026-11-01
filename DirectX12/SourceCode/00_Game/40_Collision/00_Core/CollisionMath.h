#pragma once

#include "00_Game/40_Collision/00_Core/CollisionInfo.h"

#include <cstdint>

class BoxCollider;
class CapsuleCollider;
class SphereCollider;
class ColliderBase;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : 形状の組み合わせごとの衝突判定.
**********************************************************************************/

namespace CollisionMath {
	// 呼び出す側でも形状ペアの引数順を揃える. 法線は第1引数から第2引数へ向く.
	CollisionInfo TestSampledCapsuleActivation(const CapsuleCollider& Weapon, const ColliderBase& Receiver,
		std::uint32_t ActivationId);

	CollisionInfo TestCapsuleVsCapsule(const CapsuleCollider& A, const CapsuleCollider& B);
	CollisionInfo TestCapsuleVsSphere(const CapsuleCollider& Capsule, const SphereCollider& Sphere);
	CollisionInfo TestSphereVsSphere(const SphereCollider& A, const SphereCollider& B);
	CollisionInfo TestBoxVsBox(const BoxCollider& A, const BoxCollider& B);
	CollisionInfo TestBoxVsSphere(const BoxCollider& Box, const SphereCollider& Sphere);
	CollisionInfo TestBoxVsCapsule(const BoxCollider& Box, const CapsuleCollider& Capsule);

} // namespace CollisionMath
