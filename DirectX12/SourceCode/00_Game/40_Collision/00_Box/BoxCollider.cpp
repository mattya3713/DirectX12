#include "BoxCollider.h"

#include <cmath>

#include "00_Game/40_Collision/00_Core/CollisionMath.h"
#include "99_Utility/Transform/Transform.h"

// 初期化.
BoxCollider::BoxCollider(const Transform* pOwnerTransform) noexcept
	: ColliderBase	( pOwnerTransform )
	, m_Size		{ 1.0f, 1.0f, 1.0f }
{
}

// 相手の形状に応じて判定を呼び分ける.
CollisionInfo BoxCollider::CheckCollision(const ColliderBase& Other) const
{
	if (!ShouldCollide(Other)) { return {}; }

	return Other.DispatchCollision(*this);
}

// Yaw回転後のX軸を算出.
DirectX::XMVECTOR BoxCollider::GetLocalAxisX() const noexcept
{
	DirectX::XMVECTOR axis_x{}, axis_z{};
	GetLocalAxes(axis_x, axis_z);
	return axis_x;
}

// Yaw回転後のZ軸を算出.
DirectX::XMVECTOR BoxCollider::GetLocalAxisZ() const noexcept
{
	DirectX::XMVECTOR axis_x{}, axis_z{};
	GetLocalAxes(axis_x, axis_z);
	return axis_z;
}

// 両軸の計算でsin/cosを共用.
void BoxCollider::GetLocalAxes(DirectX::XMVECTOR& OutAxisX, DirectX::XMVECTOR& OutAxisZ) const noexcept
{
	const float yaw   = m_pOwnerTransform->Rotation.y;
	const float sin_y = std::sin(yaw);
	const float cos_y = std::cos(yaw);

	OutAxisX = DirectX::XMVectorSet(cos_y, 0.0f, -sin_y, 0.0f);
	OutAxisZ = DirectX::XMVectorSet(sin_y, 0.0f,  cos_y, 0.0f);
}

// 半対角線とオフセットから外接球半径を算出.
float BoxCollider::GetBoundRadius() const noexcept
{
	const float half_x = m_Size.x * 0.5f;
	const float half_y = m_Size.y * 0.5f;
	const float half_z = m_Size.z * 0.5f;
	return std::sqrt(half_x * half_x + half_y * half_y + half_z * half_z) + GetOffsetLength();
}

// 箱同士の衝突を判定.
CollisionInfo BoxCollider::DispatchCollision(const BoxCollider& Other) const
{
	return CollisionMath::TestBoxVsBox(*this, Other);
}

// 箱とカプセルの衝突を判定.
CollisionInfo BoxCollider::DispatchCollision(const CapsuleCollider& Other) const
{
	return CollisionMath::TestBoxVsCapsule(*this, Other);
}

// 箱と球の衝突を判定.
CollisionInfo BoxCollider::DispatchCollision(const SphereCollider& Other) const
{
	return CollisionMath::TestBoxVsSphere(*this, Other);
}
