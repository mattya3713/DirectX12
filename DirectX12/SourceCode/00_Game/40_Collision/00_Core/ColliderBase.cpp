#include "ColliderBase.h"

#include <cmath>

#include "99_Utility/Transform/Transform.h"

// 初期化.
ColliderBase::ColliderBase(const Transform* pOwnerTransform) noexcept
	: m_pOwnerTransform	{ pOwnerTransform }
	, m_PositionOffset	{ 0.0f, 0.0f, 0.0f }
	, m_IsActive		{ true }
	, m_AttackAmount	{ 0.0f }
	, m_ActivationId	{ 0 }
	, m_pAttackSource	{ nullptr }
	, m_MyMask			{ eCollisionGroup::_Max }
	, m_TargetMask		{ eCollisionGroup::_Max }
	, m_CollisionEvents	{}
{
}

// Yaw回転を反映したワールド位置を算出.
DirectX::XMFLOAT3 ColliderBase::GetPosition() const noexcept
{
	const float yaw   = m_pOwnerTransform->Rotation.y;
	const float sin_y = std::sin(yaw);
	const float cos_y = std::cos(yaw);

	const DirectX::XMFLOAT3& offset = m_PositionOffset;

	DirectX::XMFLOAT3 result{};
	result.x = m_pOwnerTransform->Position.x + cos_y * offset.x + sin_y * offset.z;
	result.y = m_pOwnerTransform->Position.y + offset.y;
	result.z = m_pOwnerTransform->Position.z - sin_y * offset.x + cos_y * offset.z;
	return result;
}

// オフセットを含まない持ち主の位置を取得.
const DirectX::XMFLOAT3& ColliderBase::GetOwnerPosition() const noexcept
{
	return m_pOwnerTransform->Position;
}

// Yaw回転で変わらないオフセット長を算出.
float ColliderBase::GetOffsetLength() const noexcept
{
	const DirectX::XMFLOAT3& o = m_PositionOffset;
	return std::sqrt(o.x * o.x + o.y * o.y + o.z * o.z);
}
