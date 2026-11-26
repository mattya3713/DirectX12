#pragma once

#include <cstdint>

#include "00_Game/40_Collision/00_Core/CollisionInfo.h"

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
	/**********************************************************
	* @brief     : カプセルを判定相手の形状へ当てて衝突を判定する.
	* @param[in] : Weapon       攻撃側のカプセル.
	* @param[in] : Receiver     衝突相手の形状.
	* @param[in] : ActivationId 有効化ID (0は全て).
	* @return    : CollisionInfo 衝突結果.
	**********************************************************/
	CollisionInfo TestSampledCapsuleActivation(const CapsuleCollider& Weapon, const ColliderBase& Receiver,
		std::uint32_t ActivationId);

	/**********************************************************
	* @brief     : カプセル同士の衝突を判定する.
	* @param[in] : A 判定するカプセル.
	* @param[in] : B 判定相手のカプセル.
	* @return    : CollisionInfo 衝突結果.
	**********************************************************/
	CollisionInfo TestCapsuleVsCapsule(const CapsuleCollider& A, const CapsuleCollider& B);

	/**********************************************************
	* @brief     : 通常斬撃とプレイヤーの身体が最初に触れた時刻を求める.
	* @param[in] : Weapon ボスの刀の軌跡.
	* @param[in] : Body   プレイヤーの被弾カプセル.
	* @return    : CollisionInfo 同じフレーム内の接触結果.
	**********************************************************/
	CollisionInfo TestBossAttack1BodyContact(const CapsuleCollider& Weapon, const CapsuleCollider& Body) noexcept;

	/**********************************************************
	* @brief     : カプセルと球の衝突を判定する.
	* @param[in] : Capsule 判定するカプセル.
	* @param[in] : Sphere  判定相手の球.
	* @return    : CollisionInfo 衝突結果.
	**********************************************************/
	CollisionInfo TestCapsuleVsSphere(const CapsuleCollider& Capsule, const SphereCollider& Sphere);

	/**********************************************************
	* @brief     : 球同士の衝突を判定する.
	* @param[in] : A 判定する球.
	* @param[in] : B 判定相手の球.
	* @return    : CollisionInfo 衝突結果.
	**********************************************************/
	CollisionInfo TestSphereVsSphere(const SphereCollider& A, const SphereCollider& B);

	/**********************************************************
	* @brief     : ボックス同士の衝突を判定する.
	* @param[in] : A 判定するボックス.
	* @param[in] : B 判定相手のボックス.
	* @return    : CollisionInfo 衝突結果.
	**********************************************************/
	CollisionInfo TestBoxVsBox(const BoxCollider& A, const BoxCollider& B);

	/**********************************************************
	* @brief     : ボックスと球の衝突を判定する.
	* @param[in] : Box     判定するボックス.
	* @param[in] : Sphere  判定相手の球.
	* @return    : CollisionInfo 衝突結果.
	**********************************************************/
	CollisionInfo TestBoxVsSphere(const BoxCollider& Box, const SphereCollider& Sphere);

	/**********************************************************
	* @brief     : ボックスとカプセルの衝突を判定する.
	* @param[in] : Box     判定するボックス.
	* @param[in] : Capsule 判定相手のカプセル.
	* @return    : CollisionInfo 衝突結果.
	**********************************************************/
	CollisionInfo TestBoxVsCapsule(const BoxCollider& Box, const CapsuleCollider& Capsule);

} // namespace CollisionMath
