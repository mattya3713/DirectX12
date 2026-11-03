#pragma once

#include <vector>

class ColliderBase;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : 登録した判定を総当たりし、双方へ衝突結果を渡す.
* @pattern   : Service Locator.
**********************************************************************************/

class CollisionDetector final
{
public:
	CollisionDetector() noexcept;
	~CollisionDetector() noexcept = default;

	CollisionDetector(const CollisionDetector&)            = delete;
	CollisionDetector& operator=(const CollisionDetector&) = delete;

	// 登録した判定の衝突検出を実行.
	void ExecuteCollisionDetection();

	// 判定を登録. 所有権は移さない.
	void RegisterCollider(ColliderBase& Collider);

	// 判定の登録を解除. nullptrなら何もしない.
	void UnregisterCollider(ColliderBase* pCollider) noexcept;

	// 登録済み判定の設定. 非所有の一覧.
	const std::vector<ColliderBase*>& GetColliders() const noexcept { return m_Colliders; }

private:
	std::vector<ColliderBase*> m_Colliders; // 登録されたコライダー(非所有).
};
