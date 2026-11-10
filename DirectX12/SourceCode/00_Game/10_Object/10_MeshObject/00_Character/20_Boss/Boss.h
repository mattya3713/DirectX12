#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/Enemy.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateID.h"
#include "99_Utility/Ragdoll/RagdollComponent.h"
#include "99_Utility/StateMachine/StateMachine.h"
#include <array>

class BossCombatView;
class LegacySnowball;
class MmdlRenderer;

// EventBus用デモイベント(Boss死亡時に発行される. UI/サウンド/実績等の購読想定).
struct BossDefeatedEvent
{
	class Boss* Who = nullptr;
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/13.
* @brief     : ボスキャラクラス. Enemyの索敵AI用フィールド(TargetPos/AggroRange等)は
*            : そのまま使うが、ステート自体はBoss専用のStateMachine<Boss>で動かす
*            : (将来Boss専用の攻撃パターンを増やしていくため、EnemyStateとは別の
*            : BossState/BossStateIDを持つ. Enemy側のStateMachine<Enemy>は
*            : 未使用のまま残る(ChangeState(EnemyState::eID)はBossからは隠蔽される)).
**********************************************************************************/

class Boss final : public Enemy
{
	friend class BossCombatView; // CombatCoordinator用の限定公開Viewにだけリアクション開始を許可する.

public:
	explicit Boss(float HPMultiplier = 1.0f);
	~Boss() override;

	// 毎フレーム更新(Boss専用StateMachineのUpdate/LateUpdateを順に呼ぶ).
	void Update() override;
	void Draw() override;
	void PrepareSnowballs(MmdlRenderer& Renderer);
	bool LaunchSnowball();
	bool TryReflectSnowball(const ColliderBase* pSource) noexcept;
	void CancelSnowballs() noexcept;
	static constexpr std::size_t SnowballCapacity = 4;
	const LegacySnowball* GetSnowball(std::size_t Index) const noexcept { return Index < m_Snowballs.size() ? m_Snowballs[Index].get() : nullptr; }

	// 成立したジャスト回避を受け、現在の攻撃を止めて局所スローを開始する.
	bool TryBeginJustDodge(const ColliderBase* pSourceAttack) noexcept;
	/**********************************************************
	* @brief     : レーザー判定を経過時間から設定する.
	* @param[in] : Elapsed  発射中の経過時間(秒).
	* @param[in] : Duration 発射時間(秒).
	**********************************************************/
	void SetLaserAttackElapsed(float Elapsed, float Duration) noexcept;
	/**********************************************************
	* @brief     : レーザー判定の移動範囲を設定する.
	* @param[in] : Begin    区間の開始時間(秒).
	* @param[in] : End      区間の終了時間(秒).
	* @param[in] : Duration 発射時間(秒).
	**********************************************************/
	void SetLaserAttackInterval(float Begin, float End, float Duration) noexcept;
	const CapsuleCollider& GetLaserAttackCollider() const noexcept { return m_LaserCollider; }
	/**********************************************************
	* @brief     : 咆哮の押し出し判定を設定する.
	* @param[in] : Elapsed  咆哮の経過時間(秒).
	* @param[in] : Duration 咆哮時間(秒).
	**********************************************************/
	void SetShoutElapsed(float Elapsed, float Duration) noexcept;
	const CapsuleCollider& GetShoutCollider() const noexcept { return m_ShoutCollider; }
	/**********************************************************
	* @brief     : 着地攻撃の判定を設定する.
	* @param[in] : Active        判定の有効状態.
	* @param[in] : FrameFraction フレーム内の着地時点(0〜1).
	**********************************************************/
	void SetJumpOnlyColliderActive(bool Active, float FrameFraction = 1.0f) noexcept;
	/**********************************************************
	* @brief     : 瞬間移動の前後で衝突判定を分ける.
	* @param[in] : Before        移動前の姿勢.
	* @param[in] : After         移動後の姿勢.
	* @param[in] : FrameFraction フレーム内の移動時点(0〜1).
	**********************************************************/
	void SetJumpOnlyMotionBreak(const Transform& Before, const Transform& After, float FrameFraction) noexcept;
	void ClearAnimationCrossFade() noexcept;
	const CapsuleCollider& GetJumpOnlyCollider() const noexcept { return m_JumpOnlyCollider; }
	/**********************************************************
	* @brief     : 跳躍中の表示と予告位置を設定する.
	* @param[in] : Visible 本体を表示するか.
	* @param[in] : Warning 予告位置(xyz)と半径(w).
	**********************************************************/
	void SetJumpOnlyPresentation(bool Visible, DirectX::XMFLOAT4 Warning) noexcept { m_IsJumpOnlyVisible = Visible; m_JumpOnlyWarning = Warning; }
	bool IsJumpOnlyVisible() const noexcept { return m_IsJumpOnlyVisible; }
	const DirectX::XMFLOAT4& GetJumpOnlyWarning() const noexcept { return m_JumpOnlyWarning; }
	// 必殺など、State外からの攻撃停止でもレーザーを残さない.
	void SetAttackColliderActive(bool Active) noexcept;

public:
	// ステートを変更する(BossState::eIDから対応するステートを生成しStateMachineへ渡す).
	void ChangeState(BossState::eID Id);

	// 現在ステートIDの取得(デバッグ表示等、外部からの参照用).
	BossState::eID GetCurrentStateID() const noexcept { return m_CurrentStateID; }


	bool ActivateDeathRagdoll();

	RagdollComponent& GetRagdoll() noexcept { return m_Ragdoll; }
	const RagdollComponent& GetRagdoll() const noexcept { return m_Ragdoll; }

#if _DEBUG
	const std::string* GetDebugAnimationClip() const noexcept;
	// ラグドール中のボディとJointをワイヤー表示する.
	void DrawDebugColliders() const override;
#endif

	// 必殺撃破成立用: HP下限を無視してHPを0へ直接設定する(撃破シーケンス基盤から呼ぶ).
	void ForceKill();

	// 硬直中のヒットで積まれた吹き飛び要求を取り出して消す(BossState::ParryReactionが消費する).
	DirectX::XMFLOAT3 ConsumePendingStaggerKnockBack() noexcept
	{
		const DirectX::XMFLOAT3 velocity = m_PendingStaggerKnockBack;
		m_PendingStaggerKnockBack = { 0.0f, 0.0f, 0.0f };
		return velocity;
	}

protected:
	Transform GetMeshWorldTransform() const override
	{
		// モデルは-Z正面. 移動と攻撃の基準は+Zのまま.
		Transform transform = GetTransform();
		transform.Rotation.y += DirectX::XM_PI;
		return transform;
	}

	// 被弾リアクション: 硬直中に攻撃を命中させられた分の吹き飛びを積み、専用SEを鳴らす.
	// (硬直外の通常被弾は既定どおりノーリアクション. 吹き飛び自体はParryReactionステートが消費して動く).
	void OnDamaged(const HitEvent& Event) override;

private:
	/**********************************************************
	* @brief     : パリィ後の硬直に移行する.
	* @param[in] : TargetPosition 移動先.
	* @param[in] : TargetYawDeg   移動後の向き(度).
	* @param[in] : Duration       硬直時間(秒).
	* @param[in] : IsProjectile   飛び道具によるパリィか.
	**********************************************************/
	void EnterParryReaction(const DirectX::XMFLOAT3& TargetPosition, float TargetYawDeg, float Duration, bool IsProjectile = false);
	void UpdateDamageColliderPose();

	RagdollComponent m_Ragdoll; // 死亡時ラグドール.
	StateMachine<Boss> m_StateMachine;                        // 現在ステートの保持・更新.
	CapsuleCollider m_LaserCollider;
	CapsuleCollider m_ShoutCollider;
	Transform m_JumpOnlyTransform;
	CapsuleCollider m_JumpOnlyCollider;
	std::array<std::unique_ptr<LegacySnowball>, SnowballCapacity> m_Snowballs;
	bool m_IsJumpOnlyVisible;
	DirectX::XMFLOAT4 m_JumpOnlyWarning;
	BossState::eID m_CurrentStateID;
	float m_JustDodgeSlowRemaining;
	bool m_IsJustDodgeAttackCancelled;
	BossState::eID m_JustDodgeCancelledState;

	// 硬直中ヒットの吹き飛び要求(OnDamagedが設定し、BossState::ParryReactionが消費する. 水平成分のみ使用).
	DirectX::XMFLOAT3 m_PendingStaggerKnockBack;
};
