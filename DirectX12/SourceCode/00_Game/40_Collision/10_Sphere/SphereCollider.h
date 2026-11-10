#pragma once

#include "00_Game/40_Collision/00_Core/ColliderBase.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : 球型の当たり判定(範囲攻撃の判定等に使う想定).
* @pattern   : Visitor(二重ディスパッチ).
**********************************************************************************/

class SphereCollider final : public ColliderBase
{
public:
	// 持ち主のTransformを非所有参照する. null不可で、この判定より長く保持する.
	explicit SphereCollider(const Transform* pOwnerTransform) noexcept;
	~SphereCollider() override = default;

	// 相手との衝突を判定.
	CollisionInfo CheckCollision(const ColliderBase& Other) const override;

	// 形状種別の設定.
	eShapeType GetShapeType() const noexcept override { return eShapeType::Sphere; }

	// 半径の設定.
	float GetRadius() const noexcept { return m_Radius; }
	void SetRadius(float Radius) noexcept { m_Radius = Radius; }

	// オフセット込みの外接球半径の設定.
	float GetBoundRadius() const noexcept override;

protected:
	// 箱との衝突を判定.
	CollisionInfo DispatchCollision(const BoxCollider& Other) const override;

	// カプセルとの衝突を判定.
	CollisionInfo DispatchCollision(const CapsuleCollider& Other) const override;

	// 球同士の衝突を判定.
	CollisionInfo DispatchCollision(const SphereCollider& Other) const override;

private:
	float m_Radius; // 球の半径.
};
