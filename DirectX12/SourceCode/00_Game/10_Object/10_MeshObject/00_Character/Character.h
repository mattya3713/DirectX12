#pragma once

#include <DirectXMath.h>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "00_Game/10_Object/10_MeshObject/MeshObject.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/CharacterAccessKeys.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"
#include "00_Game/40_Collision/00_Core/HitEvent.h"
#include "99_Utility/HealthSystem/HealthSystem.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : ゲーム内キャラクターの基底クラス. MeshObjectを継承する具象クラス
*            : (見た目(PMXMesh)を持てる). HPはHealthSystemをメンバとして持つ
*            : (コンポジション. IHealthSystemを直接継承しない理由はHealthSystem.h参照).
*            : 静的な小道具やトリガー等、生命・行動を持たないGameObjectと区別するための層.
**********************************************************************************/

class Character : public MeshObject
{
public:
	// ボスの刀身の根元・先端(右手ボーン座標).
	static constexpr DirectX::XMFLOAT3 BOSS_SWORD_START{ 0.0246137f, 0.0529482f, 0.3379918f };
	static constexpr DirectX::XMFLOAT3 BOSS_SWORD_END{ 0.3911167f, 0.0574868f, -1.5737964f };
	// 接触プレビューの刀身表面を手首座標へ戻した点.
	static constexpr DirectX::XMFLOAT3 BOSS_PARRY_BLADE_POINT{ 0.401321f, 0.057572f, -0.399250f };

public:
	Character();
	const CapsuleCollider& GetPrimaryAttackCollider() const noexcept { return m_AttackCollider; }
	virtual ~Character();

	Character(const Character&)            = delete;
	Character& operator=(const Character&) = delete;
	Character(Character&&)                 = delete;
	Character& operator=(Character&&)      = delete;

	// MeshObject::Update()の後、自分の被弾コライダーが検出したヒットと、
	// 実体(Body)コライダーの押し出しを処理する.
	void Update() override;

#if _DEBUG
	// MeshObject::Draw()の後にモデルサイズを検査する(Debugビルドのみ).
	void Draw() override;

	// 被弾/攻撃判定コライダーをワイヤーフレームで描画する(Debugビルドのみ).
	// 描画中にRoot Signature/PSOを切り替えるため、全キャラのDraw()が終わった後に
	// MainScene側でまとめて呼ぶこと(メッシュ描画と混ぜるとPSO競合でクラッシュする).
	virtual void DrawDebugColliders() const;
	const CapsuleCollider& GetDebugAttackCollider(bool Secondary) const noexcept { return Secondary ? m_SecondaryAttackCollider : m_AttackCollider; }
#endif

public:
	// HP関連の情報取得.
	const HealthSystem& GetHealth() const noexcept { return m_Health; }

	/**********************************************************
	* @brief     : 最大HPと現在HPを設定.
	* @param[in] : MaxHP     最大HP.
	* @param[in] : CurrentHP 現在HP.
	**********************************************************/
	void SetHealth(float MaxHP, float CurrentHP) noexcept { m_Health.SetMaxHP(MaxHP); m_Health.SetHP(CurrentHP); }

	// パリィ演出カメラの構図計算用. 実体カプセルを包む球(ワールド座標).
	// 見た目のメッシュ全体ではなく、めり込み防止の実体判定を基準にする.
	DirectX::XMFLOAT4 GetBodyFramingSphere() const noexcept
	{
		const DirectX::XMFLOAT3 center = m_BodyCollider.GetPosition();
		const float half_height = m_BodyCollider.GetHeight() * 0.5f;
		const float radius = m_BodyCollider.GetRadius();
		return { center.x, center.y, center.z, (half_height > radius) ? half_height : radius };
	}

	float GetBodySurfaceDistanceXZ(const Character& Other) const noexcept
	{
		const DirectX::XMFLOAT3 my_pos = m_BodyCollider.GetPosition();
		const DirectX::XMFLOAT3 other_pos = Other.m_BodyCollider.GetPosition();
		const float dx = other_pos.x - my_pos.x;
		const float dz = other_pos.z - my_pos.z;
		const float center_distance = DirectX::XMVectorGetX(DirectX::XMVector2Length(DirectX::XMVectorSet(dx, dz, 0.0f, 0.0f)));
		return center_distance - m_BodyCollider.GetRadius() - Other.m_BodyCollider.GetRadius();
	}

	// デバッグ用: 現在HPを全て削って通常の死亡フローを通す(デバッグコンソールのkill_boss等から使用).
	void ApplyDebugKill() { m_Health.ApplyDamage(m_Health.GetHP()); }

	// 同一スイング重複ヒット防止の履歴を消去する(PooledEnemyFactoryの再利用リセット用.
	// ReuseKeyを持つクラスのみ呼べる. 無制限に消せると重複ヒット抑止が壊れる).
	void ClearHitHistory(CharacterAccess::ReuseKey) noexcept { m_ProcessedAttackIds.clear(); m_AcceptedAttacks.clear(); }

	// 相手の現在の攻撃がこのキャラクターへ受理されたか(前回更新分の記録は参照しない).
	bool HasAcceptedHitFromCurrentAttack(const Character& Attacker) const noexcept;

public: // 攻撃判定の制御(攻撃系Stateから呼ぶ想定).
	void SetAttackColliderActive(bool IsActive) noexcept
	{
		m_AttackCollider.SetActive(IsActive);
		m_SecondaryAttackCollider.SetActive(IsActive && m_AttackProfile == AttackProfile::PlayerSwords);
	}
	void SetAttackAmount(float AttackAmount) noexcept { m_AttackCollider.SetAttackAmount(AttackAmount); m_SecondaryAttackCollider.SetAttackAmount(AttackAmount); }
	void SetAttackColliderOffset(const DirectX::XMFLOAT3& Offset) noexcept { m_AttackCollider.SetPositionOffset(Offset); }

	bool IsAttackColliderActive() const noexcept { return m_AttackCollider.IsActive(); }
	bool IsDamageColliderActive() const noexcept { return m_DamageCollider.IsActive(); }
	void ClearAttackTrace() noexcept { m_AttackCollider.ClearSampledTrace(); m_SecondaryAttackCollider.ClearSampledTrace(); }
	bool QueueBossSwordTrace(std::span<const CapsuleCollider::SegmentSample> Samples) noexcept;
	std::uint32_t BeginBossSpinTraceWindow() noexcept;
	bool QueueBossSpinTrace(std::span<const CapsuleCollider::SegmentSample> Samples) noexcept;
	bool QueueBossLandingTrace(std::span<const CapsuleCollider::SegmentSample> Samples) noexcept;
	/**********************************************************
	* @brief     : 双剣の判定軌跡を登録.
	* @param[in] : Right 右手の軌跡.
	* @param[in] : Left  左手の軌跡.
	* @return    : bool  両方の軌跡を登録できたらtrue.
	**********************************************************/
	bool QueuePlayerSwordTrace(std::span<const CapsuleCollider::SegmentSample> Right,
		std::span<const CapsuleCollider::SegmentSample> Left) noexcept;
	std::uint32_t BeginPlayerSwordTraceWindow() noexcept;

	/**********************************************************
	* @brief     : 双剣判定の左右個別の半径倍率と中心線オフセットを設定.
	* @param[in] : RightRadiusScale 右剣の半径倍率.
	* @param[in] : RightShift       右剣の中心線オフセット.
	* @param[in] : LeftRadiusScale  左剣の半径倍率.
	* @param[in] : LeftShift        左剣の中心線オフセット.
	**********************************************************/
	void SetPlayerSwordAdjustment(float RightRadiusScale, float RightShift,
		float LeftRadiusScale, float LeftShift) noexcept;

	// 双剣判定の調整値を既定へ戻す.
	void ResetPlayerSwordAdjustment() noexcept;
	/**********************************************************
	* @brief     : 双剣の軌跡を指定時刻で取得.
	* @param[in] : ClipName           アニメーション名.
	* @param[in] : Seconds            再生時刻(秒).
	* @param[in] : BlendOffsetSeconds ブレンド時刻のオフセット(秒).
	* @param[in] : OwnerPose          所有者の姿勢.
	* @param[in] : FrameFraction      フレーム内の時刻割合(0～1).
	* @param[out]: OutRight           右剣の判定.
	* @param[out]: OutLeft            左剣の判定.
	* @return    : bool               両方取得できたらtrue.
	**********************************************************/
	bool TrySamplePlayerSwordTraceSegment(const std::string& ClipName, float Seconds, float BlendOffsetSeconds,
		const Transform& OwnerPose, float FrameFraction, CapsuleCollider::SegmentSample& OutRight,
		CapsuleCollider::SegmentSample& OutLeft) const;
	/**********************************************************
	* @brief     : ボスの剣の軌跡を指定時刻で取得.
	* @param[in] : ClipName      アニメーション名.
	* @param[in] : Seconds       再生時刻(秒).
	* @param[in] : OwnerPose     所有者の姿勢.
	* @param[in] : FrameFraction フレーム内の時刻割合(0～1).
	* @param[out]: Out           剣の判定.
	* @return    : bool          取得できたらtrue.
	**********************************************************/
	bool TrySampleBossSwordTraceSegment(const std::string& ClipName, float Seconds, const Transform& OwnerPose,
		float FrameFraction, CapsuleCollider::SegmentSample& Out) const;

public: // 被弾判定の制御(パリィ等、一時的に無敵にしたいStateから呼ぶ想定).
	void SetDamageColliderActive(bool IsActive) noexcept { m_DamageCollider.SetActive(IsActive); }

	// 実体判定の制御(押し出し専用. PooledEnemyFactoryが返却時に無効化し再利用時に再有効化する).
	void SetBodyColliderActive(bool IsActive) noexcept { m_BodyCollider.SetActive(IsActive); }

public: // エフェクト再生(フックのみ. 中身は未実装 — Effekseer/自作パーティクル等、方式決定後に実装する).

	/**********************************************************
	* @brief     : 相対位置のエフェクト再生用（未実装）.
	* @param[in] : Name   エフェクト名.
	* @param[in] : Offset 自分の位置からのオフセット.
	* @param[in] : Scale  エフェクトの大きさ.
	* @param[in] : IsUI   UI用ならtrue.
	**********************************************************/
	void PlayEffect(const std::string& Name, const DirectX::XMFLOAT3& Offset = { 0.0f, 0.0f, 0.0f }, float Scale = 1.0f, bool IsUI = false) {}

	/**********************************************************
	* @brief     : 指定位置にヒットエフェクトを再生.
	* @param[in] : Name     未使用.
	* @param[in] : WorldPos 再生するワールド座標.
	* @param[in] : Scale    未使用.
	* @param[in] : IsUI     未使用.
	**********************************************************/
	void PlayEffectAtWorldPos(const std::string& Name, const DirectX::XMFLOAT3& WorldPos, float Scale = 1.0f, bool IsUI = false);

	/**********************************************************
	* @brief     : 位置と回転を指定したエフェクト再生用（未実装）.
	* @param[in] : Name          エフェクト名.
	* @param[in] : WorldPos      ワールド座標.
	* @param[in] : EulerRotation 回転角.
	* @param[in] : Scale         エフェクトの大きさ.
	* @param[in] : IsUI          UI用ならtrue.
	**********************************************************/
	void PlayEffectAtWorldPos(const std::string& Name, const DirectX::XMFLOAT3& WorldPos, const DirectX::XMFLOAT3& EulerRotation, float Scale = 1.0f, bool IsUI = false) {}

	/**********************************************************
	* @brief     : UIエフェクト再生用（未実装）.
	* @param[in] : Name      エフェクト名.
	* @param[in] : ScreenPos スクリーン座標.
	* @param[in] : Scale     エフェクトの大きさ.
	**********************************************************/
	void PlayEffectUIAtScreenPos(const std::string& Name, const DirectX::XMFLOAT2& ScreenPos, float Scale = 1.0f) {}

protected:
	enum class AttackProfile { Default, PlayerSwords, BossSword, BossLanding, BossSpin };
	void SetAttackProfile(AttackProfile Profile) noexcept;

	// 被弾時のリアクション(派生クラスで上書き. 既定は何もしない.
	// HP減算はApplyDamage()側で済むため、ここでは見た目・挙動の反応だけを扱う).
	virtual void OnDamaged(const HitEvent& Event) {}

	/**********************************************************
	* @brief     : 実体判定のグループを設定.
	* @param[in] : MyGroup     自分のグループ.
	* @param[in] : TargetGroup 衝突対象のグループ.
	**********************************************************/
	void SetBodyCollisionMasks(eCollisionGroup MyGroup, eCollisionGroup TargetGroup) noexcept
	{
		m_BodyCollider.SetMyMask(MyGroup);
		m_BodyCollider.SetTargetMask(TargetGroup);
	}

	// ダメージ/死亡コールバックの登録
	void SetOnDamage(HealthSystem::DamageCallback Callback) { m_Health.SetOnDamage(std::move(Callback)); }
	void SetOnDeath(HealthSystem::DeathCallback Callback) { m_Health.SetOnDeath(std::move(Callback)); }

	// 特定のヒットを無視するか(派生クラスで上書き. パリィ済み攻撃のダメージ二重適用防止等に使う).
	virtual bool ShouldIgnoreHit(const CollisionInfo& Info) const noexcept { (void)Info; return false; }

	// HitEventを受けてダメージを適用する(publicにはしない. ApplyDamageは必ず
	// 自分の被弾コライダーが検出したHitEvent経由でのみ呼ばれる想定).
	void ApplyDamage(const HitEvent& Event)
	{
		m_Health.ApplyDamage(Event.AttackAmount);
		OnDamaged(Event); // 被弾リアクション(HP減算後に呼ぶ. Playerのノックバック等で上書きされる).
	}

#if _DEBUG
	// コライダーをワイヤーフレームで描画する(Debugビルドのみ. 派生クラスのDrawDebugColliders()からも呼べる).
	void DrawColliderDebug(const CapsuleCollider& Collider, const DirectX::XMFLOAT3& Color) const;
#endif

private:
	void UpdateWeaponColliders();
	/**********************************************************
	* @brief     : ボーンに合わせて武器判定を設定.
	* @param[out]: Collider    設定する判定.
	* @param[in] : Bone        ボーン名.
	* @param[in] : Start       ボーン基準の始点.
	* @param[in] : End         ボーン基準の終点.
	* @param[in] : Radius      拡大前の判定半径.
	* @param[in] : RadiusScale 判定半径の倍率.
	* @param[in] : Shift       中心線方向へのオフセット割合.
	* @return    : bool        設定できたらtrue.
	**********************************************************/
	bool SetWeaponSegment(CapsuleCollider& Collider, const char* Bone, const DirectX::XMFLOAT3& Start,
		const DirectX::XMFLOAT3& End, float Radius, float RadiusScale = 1.0f, float Shift = 0.0f);
	/**********************************************************
	* @brief     : ワールド座標から判定を設定.
	* @param[out]: Collider 設定する判定.
	* @param[in] : Start    軌跡の始点.
	* @param[in] : End      軌跡の終点.
	* @param[in] : Radius   判定の半径.
	* @return    : bool     設定できたらtrue.
	**********************************************************/
	bool SetWorldSegment(CapsuleCollider& Collider, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End, float Radius) noexcept;
	// 衝突イベントを選別し、成立した被弾を適用する.
	void ProcessHits();

	// 被弾成立時のヒットストップと演出を通知する.
	void NotifyAcceptedHit(const HitEvent& Event);

	// 実体判定の重なりを水平に解消する. 固定物や咆哮は全量、それ以外は半分押し戻す.
	void ProcessBodyCollisions();

protected:
	HealthSystem m_Health; // HP・ダメージ処理・コールバック.

	CapsuleCollider m_DamageCollider; // 被弾判定(常時CollisionDetectorに登録される).
	CapsuleCollider m_AttackCollider; // 攻撃判定(既定で非アクティブ. 攻撃系Stateが有効/無効を切り替える).
	CapsuleCollider m_SecondaryAttackCollider; // 二本目の武器判定.
	CapsuleCollider m_BodyCollider;   // 実体判定(押し出し専用. ダメージ判定とは無関係. 常時アクティブ).

	// 攻撃元ごとの処理済み有効化ID. 無視した攻撃のIDも記録する.
	// (同一スイング中は重なっても1回しかヒットさせないための記録).
	std::map<const ColliderBase*, std::uint32_t> m_ProcessedAttackIds;

private:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 今回受理した攻撃を保持する. コライダーは所有しない.
	**********************************************************************************/
	struct AcceptedAttack final
	{
		const ColliderBase* SourceCollider = nullptr; // 攻撃元の判定.
		std::uint32_t ActivationId = 0;              // 攻撃判定の有効化ID.
	};

private:
	AttackProfile m_AttackProfile; // 攻撃判定の形状.
	DirectX::XMFLOAT3 m_AttackTraceEndPosition; // 記録した武器軌跡の終点位置.
	std::vector<AcceptedAttack> m_AcceptedAttacks; // 今回受理した攻撃.
	float m_RightSwordRadiusScale; // 右剣判定の半径倍率.
	float m_RightSwordShift;       // 右剣判定の中心線オフセット.
	float m_LeftSwordRadiusScale;  // 左剣判定の半径倍率.
	float m_LeftSwordShift;        // 左剣判定の中心線オフセット.
};
