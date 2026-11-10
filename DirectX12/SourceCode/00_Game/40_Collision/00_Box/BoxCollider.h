#pragma once

#include "00_Game/40_Collision/00_Core/ColliderBase.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : 直方体(OBB)の当たり判定. 回転はYawのみ対応.
* @pattern   : Visitor(二重ディスパッチ).
**********************************************************************************/

class BoxCollider final : public ColliderBase
{
public:
	// 持ち主のTransformを非所有参照する. null不可で、この判定より長く保持する.
	explicit BoxCollider(const Transform* pOwnerTransform) noexcept;
	~BoxCollider() override = default;

	// 相手との衝突を判定.
	CollisionInfo CheckCollision(const ColliderBase& Other) const override;

	// 形状種別の設定.
	eShapeType GetShapeType() const noexcept override { return eShapeType::Box; }

	// 辺の長さの設定. X/Y/Zそれぞれの全長.
	const DirectX::XMFLOAT3& GetSize() const noexcept { return m_Size; }
	void SetSize(const DirectX::XMFLOAT3& Size) noexcept { m_Size = Size; }

	// Yaw回転後のX軸の設定.
	DirectX::XMVECTOR GetLocalAxisX() const noexcept;

	// Yaw回転後のZ軸の設定.
	DirectX::XMVECTOR GetLocalAxisZ() const noexcept;

	/**********************************************************
	* @brief      : Yaw回転後の両軸をまとめて算出.
	* @param[out] : OutAxisX X軸の出力先.
	* @param[out] : OutAxisZ Z軸の出力先.
	**********************************************************/
	void GetLocalAxes(DirectX::XMVECTOR& OutAxisX, DirectX::XMVECTOR& OutAxisZ) const noexcept;

	// 外接球半径の設定.
	float GetBoundRadius() const noexcept override;

protected:
	// 箱との衝突を判定.
	CollisionInfo DispatchCollision(const BoxCollider& Other) const override;

	// カプセルとの衝突を判定.
	CollisionInfo DispatchCollision(const CapsuleCollider& Other) const override;

	// 球との衝突を判定.
	CollisionInfo DispatchCollision(const SphereCollider& Other) const override;

private:
	DirectX::XMFLOAT3 m_Size; // 辺の長さ(X/Y/Z、全長).
};
