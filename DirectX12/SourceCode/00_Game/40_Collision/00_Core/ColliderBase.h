#pragma once

#include <DirectXMath.h>
#include <cstdint>
#include <vector>

#include "00_Game/40_Collision/00_Core/CollisionInfo.h"

struct Transform;
class BoxCollider;
class CapsuleCollider;
class SphereCollider;

// 当たり判定のグループ(ビットフラグ).
enum class eCollisionGroup : uint32_t
{
	None    = 0,
	Default = 1 << 0,

	PlayerAttack = 1 << 1, // Playerの攻撃判定.
	PlayerDamage = 1 << 2, // Playerの被弾判定.
	EnemyAttack  = 1 << 3, // Enemy/Bossの攻撃判定.
	EnemyDamage  = 1 << 4, // Enemy/Bossの被弾判定.
	PlayerParry  = 1 << 5, // Playerのパリィ判定(PlayerState::Parry中のみ有効化. EnemyAttackを検出したら成立).
	PlayerBody   = 1 << 6, // Playerの実体判定(押し出し専用. ダメージ判定とは無関係).
	EnemyBody    = 1 << 7, // Enemy/Bossの実体判定(押し出し専用. ダメージ判定とは無関係).
	StaticGeometry = 1 << 8, // レベルプリミティブの実体判定.
	BossPush = 1 << 9, // 咆哮の押し出し. 被弾や防御成功には使わない.

	_Max = 0xFFFFFFFF,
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
public:
	// 形状派生クラスからDispatchCollisionを呼べるようにフレンド登録.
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
		_Max
	};

public:
	explicit ColliderBase(const Transform* pOwnerTransform) noexcept;
	virtual ~ColliderBase() = default;

	ColliderBase(const ColliderBase&)            = delete;
	ColliderBase& operator=(const ColliderBase&) = delete;
	ColliderBase(ColliderBase&&)                 = delete;
	ColliderBase& operator=(ColliderBase&&)      = delete;

	// 毎フレーム更新(形状によっては不要. 既定では何もしない).
	virtual void Update() {}

	// 自身の形状種別.
	virtual eShapeType GetShapeType() const noexcept = 0;

	// Broad Phase用の外接球半径(ワールド座標・オフセット込みの保守的な値).
	virtual float GetBoundRadius() const noexcept = 0;

	// ワールド座標(オフセットを持ち主の回転(Yaw)で回転させてから加算したもの).
	DirectX::XMFLOAT3 GetPosition() const noexcept;

protected:
	// オフセットベクトルの長さ(BoundRadius計算用. Yaw回転で不変).
	float GetOffsetLength() const noexcept;

public: // Getter・Setter.
	// オフセット座標の取得・設定.
	const DirectX::XMFLOAT3& GetPositionOffset() const noexcept { return m_PositionOffset; }
	void SetPositionOffset(const DirectX::XMFLOAT3& PositionOffset) noexcept { m_PositionOffset = PositionOffset; }

	// 有効か否かの取得・設定(非アクティブ→アクティブへの切替時に有効化IDを振り直す).
	bool GetActive() const noexcept { return m_IsActive; }
	void SetActive(bool IsActive) noexcept
	{
		if (IsActive && !m_IsActive) { ++m_ActivationId; } // 同一スイング中の重複ヒット判定に使用.
		m_IsActive = IsActive;
	}

	// 有効化IDの取得(false→trueで切替えるたびに増加する通し番号).
	std::uint32_t GetActivationId() const noexcept { return GetAttackSource()->m_ActivationId; }
	const ColliderBase* GetAttackSource() const noexcept { return m_pAttackSource ? m_pAttackSource : this; }
	void SetAttackSource(const ColliderBase* Source) noexcept { m_pAttackSource = Source == this ? nullptr : Source; }

	// 攻撃力の取得・設定.
	float GetAttackAmount() const noexcept { return m_AttackAmount; }
	void SetAttackAmount(float AttackAmount) noexcept { m_AttackAmount = AttackAmount; }

	// 衝突情報の追加・取得・クリア(CollisionDetectorが毎フレーム更新する).
	void AddCollisionInfo(const CollisionInfo& Info) noexcept { m_CollisionEvents.push_back(Info); }
	const std::vector<CollisionInfo>& GetCollisionEvents() const noexcept { return m_CollisionEvents; }
	void ClearCollisionEvents() noexcept { m_CollisionEvents.clear(); }

	// グループマスクの取得・設定.
	void SetMyMask(eCollisionGroup MyMask) noexcept { m_MyMask = MyMask; }
	void SetTargetMask(eCollisionGroup TargetMask) noexcept { m_TargetMask = TargetMask; }
	eCollisionGroup GetMyMask() const noexcept { return m_MyMask; }
	eCollisionGroup GetTargetMask() const noexcept { return m_TargetMask; }

	// 相手と衝突すべきか(お互いのマスクが噛み合っているかを両方向でチェック).
	bool ShouldCollide(const ColliderBase& Other) const noexcept
	{
		const bool a_targets_b = (m_TargetMask & Other.m_MyMask) != eCollisionGroup::None;
		const bool b_targets_a = (Other.m_TargetMask & m_MyMask) != eCollisionGroup::None;
		return a_targets_b && b_targets_a;
	}

	// 他のColliderとの衝突判定.
	virtual CollisionInfo CheckCollision(const ColliderBase& Other) const = 0;

protected:
	// 登録順に左右されないよう、CollisionMathへは形状ペアごとの引数順で渡す.
	virtual CollisionInfo DispatchCollision(const BoxCollider& Other) const = 0;
	virtual CollisionInfo DispatchCollision(const CapsuleCollider& Other) const = 0;
	virtual CollisionInfo DispatchCollision(const SphereCollider& Other) const = 0;

protected:
	const Transform* m_pOwnerTransform; // 持ち主のTransform(非所有. 持ち主と同じ寿命であることが前提).

	DirectX::XMFLOAT3 m_PositionOffset { 0.0f, 0.0f, 0.0f };
	bool  m_IsActive     = true;
	float m_AttackAmount = 0.0f;

	std::uint32_t m_ActivationId = 0; // 有効化の通し番号(false→trueで切替るたびに増加).
	const ColliderBase* m_pAttackSource = nullptr;

	eCollisionGroup m_MyMask     = eCollisionGroup::_Max; // 自身が所属するグループ.
	eCollisionGroup m_TargetMask = eCollisionGroup::_Max; // 衝突対象とするグループ.

	std::vector<CollisionInfo> m_CollisionEvents; // 検出された衝突情報のリスト(1フレーム分).
};
