#pragma once

#include <DirectXMath.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 重力・水平減衰と速度からの移動量計算.
**********************************************************************************/

class PhysicsBody final
{
public:
	PhysicsBody() noexcept;
	~PhysicsBody() noexcept = default;

	PhysicsBody(const PhysicsBody&)            = delete;
	PhysicsBody& operator=(const PhysicsBody&) = delete;

	/**********************************************************
	* @brief     : 下向きの重力を速度へ反映.
	* @param[in] : DeltaTime 経過時間(秒).
	* @param[in] : Gravity   重力加速度(単位/秒^2).
	**********************************************************/
	void ApplyGravity(float DeltaTime, float Gravity) noexcept;

	/**********************************************************
	* @brief     : 水平速度を指数減衰.
	* @param[in] : DeltaTime   経過時間(秒).
	* @param[in] : DampingRate 減衰率(1/秒).
	**********************************************************/
	void ApplyDamping(float DeltaTime, float DampingRate) noexcept;

	// 経過秒から移動量を算出. 位置への反映は呼び出し側で行う.
	DirectX::XMFLOAT3 Integrate(float DeltaTime) const noexcept;

	// 速度の設定.
	const DirectX::XMFLOAT3& GetVelocity() const noexcept { return m_Velocity; }
	void SetVelocity(const DirectX::XMFLOAT3& Velocity) noexcept { m_Velocity = Velocity; }

private:
	DirectX::XMFLOAT3 m_Velocity; // 現在の速度(単位/秒).
};
