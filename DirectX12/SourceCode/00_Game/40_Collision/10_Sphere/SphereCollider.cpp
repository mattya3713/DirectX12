#include "SphereCollider.h"

#include <cmath>

#include "00_Game/40_Collision/00_Core/CollisionMath.h"

// 初期化.
SphereCollider::SphereCollider(const Transform* pOwnerTransform) noexcept
	: ColliderBase	( pOwnerTransform )
	, m_Radius		{ 0.5f }
{
}

// 相手の形状に応じて判定を呼び分ける.
CollisionInfo SphereCollider::CheckCollision(const ColliderBase& Other) const
{
	if (!ShouldCollide(Other)) { return {}; }

	return Other.DispatchCollision(*this);
}

// オフセット込みの外接球半径を算出.
float SphereCollider::GetBoundRadius() const noexcept
{
	return m_Radius + GetOffsetLength();
}

// 箱と球の衝突を判定.
CollisionInfo SphereCollider::DispatchCollision(const BoxCollider& Other) const
{
	// 判定関数へは箱を先に渡す.
	return CollisionMath::TestBoxVsSphere(Other, *this);
}

// カプセルと球の衝突を判定.
CollisionInfo SphereCollider::DispatchCollision(const CapsuleCollider& Other) const
{
	// 判定関数へはカプセルを先に渡す.
	return CollisionMath::TestCapsuleVsSphere(Other, *this);
}

// 球同士の衝突を判定.
CollisionInfo SphereCollider::DispatchCollision(const SphereCollider& Other) const
{
	return CollisionMath::TestSphereVsSphere(*this, Other);
}
