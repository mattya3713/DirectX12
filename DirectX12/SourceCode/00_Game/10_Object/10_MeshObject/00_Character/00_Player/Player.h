#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/Character.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/PlayerAccessKeys.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateID.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateBase.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"
#include "00_Game/60_Combat/AttackIdentity.h"
#include "99_Utility/StateMachine/StateMachine.h"

class Boss;
class PlayerCombatView;
namespace PlayerState { class Combat; }

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : プレイヤークラス. 
*			 : StateMachine<Player>とPlayerStateで構成されるステートマシンを持つ.
* @pattern   : FSM.
**********************************************************************************/

class Player final : public Character
{
	friend class PlayerCombatView; // CombatCoordinator用の限定公開Viewにだけリアクション設定を許可する.

public:
	Player();
	~Player() override; // defaultから変更(パリィ判定コライダーの登録解除が必要なため).

	// 毎フレーム更新(現在ステートのUpdate/LateUpdateを順に呼ぶ).
	void Update() override;

	// 描画(player.msknは正面が-Zで作られているため、デバッグパネルで調整したオフセット角を描画時に加算する).
	void Draw() override;
	void DrawJustDodgeAfterimages();
	void StartJustDodgeAfterimages() noexcept;
	void StartFinisherAfterimages(float Duration) noexcept;
	void SetFinisherAfterimageEmission(bool Enabled) noexcept;
	void ClearJustDodgeAfterimages() noexcept;
	void StartJustDodgeCounterEffect(Boss* pTarget) noexcept;
	void ClearJustDodgeCounterEffect() noexcept;

protected:
	Transform GetMeshWorldTransform() const override;

public:

#if _DEBUG
	bool TryGetAfterimageDebugSample(size_t Slot, unsigned int& Serial, DirectX::XMFLOAT3& Position,
		float& Alpha, std::uint64_t& CpuPoseHash, std::uint64_t& UploadPoseHash) const noexcept;

	// モデル正面のYawオフセット(度)を取得・設定する(デバッグパネルからの調整用).
	float GetModelFrontOffsetDeg() const noexcept { return m_ModelFrontOffsetDeg; }
	void  SetModelFrontOffsetDeg(float OffsetDeg) noexcept { m_ModelFrontOffsetDeg = OffsetDeg; }
	void SetFootIKDebugEnabled(bool Enabled) noexcept { m_FootIKDebugEnabled = Enabled; }

	// 被弾/攻撃判定に加えパリィ判定コライダーもワイヤーフレームで描画する(Debugビルドのみ.
	// MainScene側で全キャラのDraw()が終わった後にまとめて呼ぶこと).
	void DrawDebugColliders() const;
#endif

public: // Getter・Setter.

	// 現フレームの移動ベクトル(ワールド空間、Y成分は常に0).
	const DirectX::XMFLOAT3& GetMoveVec() const noexcept { return m_MoveVec; }
	void SetMoveVec(const DirectX::XMFLOAT3& MoveVec, PlayerAccess::MovementKey) noexcept { m_MoveVec = MoveVec; }

	// ノックバック初速の取得(OnDamaged()が設定する. KnockBack StateがEnter時に受け取る).
	const DirectX::XMFLOAT3& GetKnockBackVelocity() const noexcept { return m_KnockBackVelocity; }

	// 走り移動速度(単位/秒)の取得・設定(有限の非負値だけ受理).
	float GetRunMoveSpeed() const noexcept { return m_RunMoveSpeed; }
	void SetRunMoveSpeed(float Speed) noexcept { if (std::isfinite(Speed) && Speed >= 0.0f) { m_RunMoveSpeed = Speed; } }

#if _DEBUG
	// 走りアニメの自動連動の取得・設定(既定true. falseで手動倍率を使う).
	bool IsRunAutoAnimSpeed() const noexcept { return m_IsRunAutoAnimSpeed; }
	void SetRunAutoAnimSpeed(bool Enabled) noexcept { m_IsRunAutoAnimSpeed = Enabled; }

	// 走りアニメの手動倍率の取得・設定(正の有限値だけ受理).
	float GetRunManualAnimSpeed() const noexcept { return m_RunManualAnimSpeed; }
	void SetRunManualAnimSpeed(float Speed) noexcept { if (std::isfinite(Speed) && Speed > 0.0f) { m_RunManualAnimSpeed = Speed; } }

	// Runが最後に適用した再生倍率の取得(表示用).
	float GetDebugRunAnimSpeed() const noexcept { return m_DebugRunAnimSpeed; }
	void SetDebugRunAnimSpeed(float Speed) noexcept { m_DebugRunAnimSpeed = Speed; }
	const PlayerState::Combat* GetDebugCombatState() const noexcept;
	const std::string* GetDebugAnimationClip() const noexcept;
#endif

	// 現在ステートIDの取得(デバッグ表示等、外部からの参照用).
	PlayerState::eID GetCurrentStateID() const noexcept { return m_CurrentStateID; }

	// コンボ数・必殺ゲージの取得.
	int GetCombo() const noexcept { return m_Combo; }
	float GetCurrentUltValue() const noexcept { return m_CurrentUltValue; }
	float GetMaxUltValue() const noexcept { return m_MaxUltValue; }

	// コンボ数に応じた倍率(コンボが増えるほど獲得量が増える. 攻撃/必殺ゲージ獲得量の計算に使う).
	float ComboMultiplier() const noexcept { return 1.0f + (static_cast<float>(m_Combo) / 100.0f) * 0.05f; }

	// コンボ数・必殺ゲージの変更(攻撃系Stateのみ呼べる).
	void AddCombo(int Amount, PlayerAccess::ComboEconomyKey) noexcept { m_Combo += Amount; }
	void ResetCombo(PlayerAccess::ComboEconomyKey) noexcept { m_Combo = 0; }
	void AddUltValue(float Amount, PlayerAccess::ComboEconomyKey) noexcept { m_CurrentUltValue = std::clamp(m_CurrentUltValue + Amount, 0.0f, m_MaxUltValue); }
	void ResetUltValue(PlayerAccess::ComboEconomyKey) noexcept { m_CurrentUltValue = 0.0f; }
	void ConsumeFinisherUlt(PlayerAccess::FinisherKey) noexcept { m_CurrentUltValue = 0.0f; }

	// 【撃破シーケンス】Boss瀕死時の必殺ゲージ自動チャージ(MainSceneから呼ぶ. 最大値に対する割合で加算).
	// Passkeyを要求しない公開窓口(ゲーム進行システムからの加算専用. 通常の加算はComboEconomyKey経由).
	void ChargeUltByRatio(float MaxRatio) noexcept { m_CurrentUltValue = std::clamp(m_CurrentUltValue + m_MaxUltValue * MaxRatio, 0.0f, m_MaxUltValue); }

	// リアクション目標が設定されているか(PlayerState::Parryが毎フレーム確認する).
	bool HasParryReactionTarget() const noexcept { return m_HasParryReactionTarget; }
	const DirectX::XMFLOAT3& GetParryReactionTargetPos() const noexcept { return m_ParryReactionTargetPos; }
	float GetParryReactionTargetYawDeg() const noexcept { return m_ParryReactionTargetYawDeg; }
	float GetParryReactionDuration() const noexcept { return m_ParryReactionDuration; }

	// リアクション消費完了をPlayerState::Parry自身が通知する(次回また使えるようフラグを戻すだけ).
	void ClearParryReactionTarget() noexcept { m_HasParryReactionTarget = false; }

	// パリィ判定コライダーの有効/無効(PlayerState::Parryが構え中だけ有効化する).
	void SetParryColliderActive(bool IsActive) noexcept { m_ParryCollider.SetActive(IsActive); }

	// パリィ判定の結果(PlayerState::Parryが毎フレーム確認する. EnemyAttackを検出したら成立とみなす).
	const std::vector<CollisionInfo>& GetParryCollisionEvents() const noexcept { return m_ParryCollider.GetCollisionEvents(); }

	// 攻撃判定のヒット結果(攻撃系Stateがヒット演出を追加する用途に限定して参照してよい).
	const std::vector<CollisionInfo>& GetAttackCollisionEvents() const noexcept { return m_AttackCollider.GetCollisionEvents(); }

#if _DEBUG
	// Combat Debug HUD用の有効状態取得(表示専用. ロジックは変更しない).
	bool IsParryColliderActive() const noexcept { return m_ParryCollider.GetActive(); }
#endif

	// パリィ成立した攻撃の有効化IDを記録する(ProcessHitsがダメージ二重適用を防ぐために参照する).
	void NotifyParriedAttack(std::uint32_t ActivationId, const ColliderBase* Source = nullptr) noexcept
	{
		m_LastParriedAttack = AttackIdentity::From(Source, ActivationId);
		// キャンセル時点まで検出済みの同じ攻撃も受け流す. 次の攻撃には広げない.
		m_LastParriedAttackEndId = m_LastParriedAttack.Source ?
			(std::max)(ActivationId, m_LastParriedAttack.Source->GetActivationId()) : 0;
	}

public:
	// ステートを変更する(PlayerState::eIDから対応するステートを生成しStateMachineへ渡す).
	void ChangeState(PlayerState::eID Id);

private:
	void EnterParryReaction(const DirectX::XMFLOAT3& TargetPosition, float TargetYawDeg, float Duration) noexcept
	{
		m_ParryReactionTargetPos    = TargetPosition;
		m_ParryReactionTargetYawDeg = TargetYawDeg;
		m_ParryReactionDuration     = Duration;
		m_HasParryReactionTarget    = true;
	}

	// 自分の攻撃が相手にヒットした瞬間を処理する(コンボ加算・必殺ゲージ獲得・画面揺れ. コンボフロー用).
	void ProcessAttackHits();
	void UpdateJustDodgeCounterEffect();
	void UpdateDamageColliderPose();

	void UpdateDodgeYawCompare();

protected:
	// 被弾リアクション: 吹き飛び方向を計算してKnockBack Stateへ遷移する.
	// (Boss/Enemyは既定の空実装のまま. ノックバック初速はKnockBack StateがGetKnockBackVelocity()で受け取る.)
	void OnDamaged(const HitEvent& Event) override;

	// パリィでキャンセルした攻撃の残留判定を無視する.
	bool ShouldIgnoreHit(const CollisionInfo& Info) const noexcept override
	{
		return m_LastParriedAttack.MatchesThrough(Info.OtherCollider, Info.AttackActivationId, m_LastParriedAttackEndId);
	}

private:
	StateMachine<Player> m_StateMachine;					// 現在ステートの保持・更新.
	CapsuleCollider       m_ParryCollider;					// パリィ判定専用(m_DamageColliderとは別物. Parry中のみ有効).
	DirectX::XMFLOAT3    m_MoveVec        { 0.0f, 0.0f, 0.0f };	// 現フレームの移動ベクトル.
	DirectX::XMFLOAT3    m_KnockBackVelocity{ 0.0f, 0.0f, 0.0f };	// ノックバック初速(OnDamagedが計算し、KnockBack Stateが消費する).
	float                m_RunMoveSpeed   = 8.0f;				// 走り移動速度(単位/秒).
#if _DEBUG
	bool                 m_IsRunAutoAnimSpeed = true;		// 走りアニメの自動連動(既定true).
	float                m_RunManualAnimSpeed = 1.0f;		// 走りアニメの手動倍率.
	float                m_DebugRunAnimSpeed  = 1.0f;		// Runが最後に適用した再生倍率(表示用).
#endif
	PlayerState::eID     m_CurrentStateID = PlayerState::eID::None;	// 現在ステートID(デバッグ表示用).
	Boss* m_pJustDodgeCounterTarget = nullptr; // 非所有. 参照前に現Serviceとの一致を確認する.
	float m_JustDodgeCounterElapsed = 0.0f;
	bool m_IsJustDodgeCounterPending = false;
	AttackIdentity m_LastParriedAttack{};
	std::uint32_t m_LastParriedAttackEndId = 0;
	std::map<const ColliderBase*, std::uint32_t> m_ProcessedHitAttackIds;	// 相手コライダーごとに最後にヒット判定した攻撃の有効化ID(同一スイングの重複加算防止).
	// モデル正面軸のズレ補正角(度). player.msknは-Z正面のため既定で180.
	// 描画時の向き補正はReleaseでも必要なため、調整用のGetter/SetterのみDEBUG限定にしてメンバは常に持つ.
	float m_ModelFrontOffsetDeg = 180.0f;

	// 回避入りの表示のみを補償する. 判定用Transformには反映しない.
	bool  m_IsDodgeYawCompare  = true;
	float m_DodgeYawOffsetRad  = 0.0f;
	float m_DodgeYawSeedRad    = 0.0f;
	float m_DodgeYawElapsedSec = 0.0f;

	// 走りから攻撃へつなぐときの足沈み込みを防ぐ.
	bool m_IsCombatFootClearanceCompare = true;
	// 直前の遷移がRun→AttackCombo_0だったか(その遷移のブレンド中だけ補正する).
	bool m_IsRunAttackFootClearance = false;
	// 直前の遷移がIdle→Runだったか(そのクロスフェード中だけ補正する).
	bool m_IsIdleRunFootClearance = false;
	// 直前の遷移がRun→Idleだったか(そのクロスフェード中だけ補正する).
	bool m_IsRunIdleFootClearance = false;
	// Idle→Runの足沈み込み補正(環境変数で無効化できる).
	bool m_IsRunEntryClearanceCompare = true;
	// Run→Idleの足沈み込み補正(環境変数で無効化できる).
	bool m_IsRunStopClearanceCompare = true;

#if _DEBUG
	bool m_FootIKDebugEnabled = false;
#endif

	int   m_Combo           = 0;		// 現在のコンボ数.
	float m_CurrentUltValue = 0.0f;	// 必殺ゲージ(現在値).
	float m_MaxUltValue     = 10000.0f;	// 必殺ゲージ(最大値).

	// パリィ成立時のリアクション目標(CombatCoordinatorが設定、PlayerState::Parryが消費する).
	bool              m_HasParryReactionTarget    = false;
	DirectX::XMFLOAT3 m_ParryReactionTargetPos    { 0.0f, 0.0f, 0.0f };
	float             m_ParryReactionTargetYawDeg = 0.0f;
	float             m_ParryReactionDuration     = 0.0f;
};
