#include "stdafx.h"
#include "PhysicsBody.h"

#include <cmath>

// 初期化.
PhysicsBody::PhysicsBody() noexcept
	: m_Velocity	{ 0.0f, 0.0f, 0.0f }
{
}

// 重力を速度へ反映.
void PhysicsBody::ApplyGravity(float DeltaTime, float Gravity) noexcept
{
	m_Velocity.y -= Gravity * DeltaTime;
}

// 水平速度を減衰.
void PhysicsBody::ApplyDamping(float DeltaTime, float DampingRate) noexcept
{
	// 落下速度は減衰させない.
	const float damping = std::exp(-DampingRate * DeltaTime);
	m_Velocity.x *= damping;
	m_Velocity.z *= damping;
}

// 現在の速度から移動量を算出.
DirectX::XMFLOAT3 PhysicsBody::Integrate(float DeltaTime) const noexcept
{
	return { m_Velocity.x * DeltaTime, m_Velocity.y * DeltaTime, m_Velocity.z * DeltaTime };
}
