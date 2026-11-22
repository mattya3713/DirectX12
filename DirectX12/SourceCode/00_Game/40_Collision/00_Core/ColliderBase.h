#pragma once

#include <cstdint>
#include <vector>

#include <Windows.h>
#include <DirectXMath.h>

#include "00_Game/40_Collision/00_Core/CollisionInfo.h"

struct Transform;
class BoxCollider;
class CapsuleCollider;
class SphereCollider;

// 当たり判定のグループ(ビットフラグ).
enum class eCollisionGroup : uint32_t
{
	None           = 0,
	Default        = 1 << 0,

	PlayerAttack   = 1 << 1, // Playerの攻撃判定.
	PlayerDamage   = 1 << 2, // Playerの被弾判定.
	EnemyAttack    = 1 << 3, // Enemy/Bossの攻撃判定.
	EnemyDamage    = 1 << 4, // Enemy/Bossの被弾判定.
	PlayerParry    = 1 << 5, // Playerのパリィ判定.
	PlayerBody     = 1 << 6, // Playerの実体判定(押し出し用).
	EnemyBody      = 1 << 7, // Enemy/Bossの実体判定(押し出し用).
	StaticGeometry = 1 << 8, // レベルプリミティブの実体判定.
	BossPush       = 1 << 9, // 咆哮の押し出し. 被弾や防御成功には使わない.

	_Max = 0xFFFFFFFF, // 全グループ.
};
DEFINE_ENUM_FLAG_OPERATORS(eCollisionGroup)

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : 当たり判定の基底クラス.
* @pattern   : Visitor(二重ディスパッチ).
**********************************************************************************/

class ColliderBase
{
	// 形状ペアで相手側のDispatchCollisionを呼ぶために必要.
	friend class BoxCollider;
	friend class CapsuleCollider;
	friend class SphereCollider;

public:
	// 当たり判定の形状.
	enum class eShapeType : uint32_t
	{
		Box = 0,
		Capsule,
		Sphere,
		_MAX
	};

public:
	explicit ColliderBase(const Transform* pOwnerTransform) noexcept;
	virtual ~ColliderBase() = default;

	ColliderBase(const ColliderBase&)            = delete;
	ColliderBase& operator=(const ColliderBase&) = delete;
	ColliderBase(ColliderBase&&)                 = delete;
	ColliderBase& operator=(ColliderBase&&)      = delete;

	virtual void Update() {}

	// 衝突結果を追加.
	void AddCollisionInfo(const CollisionInfo& Info) { m_CollisionEvents.push_back(Info); }

	void ClearCollisionEvents() noexcept { m_CollisionEvents.clear(); }

	// 双方の対象マスクが一致するか.
	bool ShouldCollide(const ColliderBase& Other) const noexcept
	{
		const bool a_targets_b = (m_TargetMask & Other.m_MyMask) != eCollisionGroup::None;
		const bool b_targets_a = (Other.m_TargetMask & m_MyMask) != eCollisionGroup::None;
		return a_targets_b && b_targets_a;
	}

	// 相手との衝突を判定.
	virtual CollisionInfo CheckCollision(const ColliderBase& Other) const = 0;

	// 形状種別の設定.
	virtual eShapeType GetShapeType() const noexcept = 0;

	// 外接球半径の設定. ワールド座標のオフセットを含む保守的な値.
	virtual float GetBoundRadius() const noexcept = 0;

	// ワールド位置の設定. オフセットを持ち主のYawで回して加算.
	DirectX::XMFLOAT3 GetPosition() const noexcept;

	// オフセットを含まない持ち主の位置を取得.
	const DirectX::XMFLOAT3& GetOwnerPosition() const noexcept;

	// オフセット座標の設定.
	const DirectX::XMFLOAT3& GetPositionOffset() const noexcept { return m_PositionOffset; }
	void SetPositionOffset(const DirectX::XMFLOAT3& PositionOffset) noexcept { m_PositionOffset = PositionOffset; }

	// 有効状態の設定. 無効から有効へ変わると攻撃IDを進める.
	bool IsActive() const noexcept { return m_IsActive; }
	void SetActive(bool IsActive) noexcept
	{
		if (IsActive && !m_IsActive) { ++m_ActivationId; }
		m_IsActive = IsActive;
	}

	// 攻撃IDの設定. 攻撃元を共有する場合は元のIDを使う.
	std::uint32_t GetActivationId() const noexcept { return GetAttackSource()->m_ActivationId; }

	// 攻撃元の設定. 非所有. nullptrまたは自身なら、この判定を攻撃元にする.
	const ColliderBase* GetAttackSource() const noexcept { return m_pAttackSource ? m_pAttackSource : this; }
	void SetAttackSource(const ColliderBase* Source) noexcept { m_pAttackSource = Source == this ? nullptr : Source; }

	// 攻撃力の設定.
	float GetAttackAmount() const noexcept { return m_AttackAmount; }
	void SetAttackAmount(float AttackAmount) noexcept { m_AttackAmount = AttackAmount; }

	// 衝突結果の設定. CollisionDetectorが毎フレーム更新.
	const std::vector<CollisionInfo>& GetCollisionEvents() const noexcept { return m_CollisionEvents; }

	// 所属グループの設定.
	eCollisionGroup GetMyMask() const noexcept { return m_MyMask; }
	void SetMyMask(eCollisionGroup MyMask) noexcept { m_MyMask = MyMask; }

	// 衝突対象グループの設定.
	eCollisionGroup GetTargetMask() const noexcept { return m_TargetMask; }
	void SetTargetMask(eCollisionGroup TargetMask) noexcept { m_TargetMask = TargetMask; }

protected:
	// 外接球の計算に使うオフセットの長さ.
	float GetOffsetLength() const noexcept;

	// 登録順によらず、形状ペアごとの順でCollisionMathへ渡す.
	virtual CollisionInfo DispatchCollision(const BoxCollider& Other) const = 0;
	virtual CollisionInfo DispatchCollision(const CapsuleCollider& Other) const = 0;
	virtual CollisionInfo DispatchCollision(const SphereCollider& Other) const = 0;

protected:
	const Transform* m_pOwnerTransform; // 持ち主の姿勢(非所有、判定より長く生存すること).

	DirectX::XMFLOAT3 m_PositionOffset; // 持ち主からの位置オフセット.

	bool  m_IsActive;     // 判定が有効か.
	float m_AttackAmount; // 攻撃力.

	std::uint32_t m_ActivationId; // 無効から有効へ変わるたびに増やす攻撃ID.

	const ColliderBase* m_pAttackSource; // 攻撃元(非所有、nullptrなら自身).

	eCollisionGroup m_MyMask;     // 所属グループ.
	eCollisionGroup m_TargetMask; // 衝突対象グループ.

	std::vector<CollisionInfo> m_CollisionEvents; // 今フレームの衝突結果.
};
