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
	~Player() override;
	Player(const Player&) = delete;
	Player& operator=(const Player&) = delete;
	Player(Player&&) = delete;
	Player& operator=(Player&&) = delete;

	// 毎フレーム更新(現在ステートのUpdate/LateUpdateを順に呼ぶ).
	void Update() override;

	void DrawJustDodgeAfterimages();
	void StartJustDodgeAfterimages() noexcept;
	void StartFinisherAfterimages(float Duration) noexcept;
	void SetFinisherAfterimageEmission(bool Enabled) noexcept;
	void ClearJustDodgeAfterimages() noexcept;
	void StartJustDodgeCounterEffect(Boss* pTarget) noexcept;
	void ClearJustDodgeCounterEffect() noexcept;

	// ステートを変更.
	void ChangeState(PlayerState::eID Id);

#if _DEBUG
	/**********************************************************
	* @brief     : 残像のデバッグ情報を取得.
	* @param[in] : Slot           残像の番号.
	* @param[out]: Serial         残像の識別番号.
	* @param[out]: Position       残像の位置.
	* @param[out]: Alpha          残像の不透明度.
	* @param[out]: CpuPoseHash    CPU側の姿勢ハッシュ.
	* @param[out]: UploadPoseHash 描画用の姿勢ハッシュ.
	* @return    : bool           有効な残像を取得できたらtrue.
	**********************************************************/
	bool TryGetAfterimageDebugSample(size_t Slot, unsigned int& Serial, DirectX::XMFLOAT3& Position,
		float& Alpha, std::uint64_t& CpuPoseHash, std::uint64_t& UploadPoseHash) const noexcept;

	// モデル正面のYawオフセットの設定(度).
	float GetModelFrontOffsetDeg() const noexcept { return m_ModelFrontOffsetDeg; }
	void  SetModelFrontOffsetDeg(float OffsetDeg) noexcept { m_ModelFrontOffsetDeg = OffsetDeg; }
	// デバッグ用の足IK設定.
	bool IsFootIKDebugEnabled() const noexcept { return m_FootIKDebugEnabled; }
	void SetFootIKDebugEnabled(bool Enabled) noexcept { m_FootIKDebugEnabled = Enabled; }

	// 被弾/攻撃判定に加えパリィ判定コライダーもワイヤーフレームで描画する(Debugビルドのみ.
	// MainScene側で全キャラのDraw()が終わった後にまとめて呼ぶこと).
	void DrawDebugColliders() const;
#endif

public: // Getter・Setter.

	// 移動ベクトルの設定(ワールド空間).
	const DirectX::XMFLOAT3& GetMoveVec() const noexcept { return m_MoveVec; }
	void SetMoveVec(const DirectX::XMFLOAT3& MoveVec, PlayerAccess::MovementKey) noexcept { m_MoveVec = MoveVec; }

	// ノックバック初速の取得(OnDamaged()が設定する. KnockBack StateがEnter時に受け取る).
	const DirectX::XMFLOAT3& GetKnockBackVelocity() const noexcept { return m_KnockBackVelocity; }

	// 走り移動速度の設定(単位/秒、有限の非負値のみ).
	float GetRunMoveSpeed() const noexcept { return m_RunMoveSpeed; }
	void SetRunMoveSpeed(float Speed) noexcept { if (std::isfinite(Speed) && Speed >= 0.0f) { m_RunMoveSpeed = Speed; } }

#if _DEBUG
	// 走りアニメ速度の自動連動の設定(falseで手動倍率を使う).
	bool IsRunAutoAnimSpeed() const noexcept { return m_IsRunAutoAnimSpeed; }
	void SetRunAutoAnimSpeed(bool Enabled) noexcept { m_IsRunAutoAnimSpeed = Enabled; }

	// 走りアニメの手動倍率の設定(正の有限値のみ).
	float GetRunManualAnimSpeed() const noexcept { return m_RunManualAnimSpeed; }
	void SetRunManualAnimSpeed(float Speed) noexcept { if (std::isfinite(Speed) && Speed > 0.0f) { m_RunManualAnimSpeed = Speed; } }

	// 走りアニメの適用倍率の設定(デバッグ表示用).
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

	// 刀によるパリィの受付終端(フレーム内の時刻、非受付は負).
	void SetSwordParryEnd(float Fraction) noexcept { m_SwordParryEnd = Fraction; }
	float GetSwordParryContactSeconds() const noexcept { return m_SwordParryContactSeconds; }
	void ClearSwordParryContact() noexcept { m_SwordParryContactSeconds = -1.0f; }
	void ResolveBossSwordParry(const class Boss& Attacker);

	// パリィ判定の結果(PlayerState::Parryが毎フレーム確認する. EnemyAttackを検出したら成立とみなす).
	const std::vector<CollisionInfo>& GetParryCollisionEvents() const noexcept { return m_ParryCollider.GetCollisionEvents(); }

	// 攻撃判定のヒット結果(攻撃系Stateがヒット演出を追加する用途に限定して参照してよい).
	const std::vector<CollisionInfo>& GetAttackCollisionEvents() const noexcept { return m_AttackCollider.GetCollisionEvents(); }

#if _DEBUG
	// Combat Debug HUD用の有効状態取得(表示専用. ロジックは変更しない).
	bool IsParryColliderActive() const noexcept { return m_ParryCollider.IsActive(); }
#endif

	/**********************************************************
	* @brief     : パリィした攻撃を記録.
	* @param[in] : ActivationId 攻撃の有効化ID.
	* @param[in] : Source       攻撃元コライダー.
	**********************************************************/
	void NotifyParriedAttack(std::uint32_t ActivationId, const ColliderBase* Source = nullptr) noexcept
	{
		m_LastParriedAttack = AttackIdentity::From(Source, ActivationId);
		// キャンセル時点まで検出済みの同じ攻撃も受け流す. 次の攻撃には広げない.
		m_LastParriedAttackEndId = m_LastParriedAttack.Source ?
			(std::max)(ActivationId, m_LastParriedAttack.Source->GetActivationId()) : 0;
	}

protected:
	// モデル正面と回避時の表示角度を補正.
	Transform GetMeshWorldTransform() const override;

	// 被弾リアクション: 吹き飛び方向を計算してKnockBack Stateへ遷移する.
	// (Boss/Enemyは既定の空実装のまま. ノックバック初速はKnockBack StateがGetKnockBackVelocity()で受け取る.)
	void OnDamaged(const HitEvent& Event) override;

	// パリィでキャンセルした攻撃の残留判定を無視する.
	bool ShouldIgnoreHit(const CollisionInfo& Info) const noexcept override
	{
		return m_LastParriedAttack.MatchesThrough(Info.OtherCollider, Info.AttackActivationId, m_LastParriedAttackEndId);
	}

private:
	/**********************************************************
	* @brief     : パリィ成立後の目標姿勢を設定.
	* @param[in] : TargetPosition 目標位置.
	* @param[in] : TargetYawDeg   目標の向き(度).
	* @param[in] : Duration       リアクション時間(秒).
	**********************************************************/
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
	// 足IKと足沈み補正を現在のステートに合わせる.
	void UpdateFootAnimationSettings();

	void UpdateDamageColliderPose();

	void UpdateDodgeYawCompare();

private:
	StateMachine<Player> m_StateMachine;  // ステートの保持・更新.
	CapsuleCollider m_ParryCollider;      // パリィ判定専用.
	DirectX::XMFLOAT3 m_PreviousParryBlade; // 更新前の右刀の表面点.
	float m_PreviousParryClip;             // 更新前の構え時刻.
	float m_SwordParryEnd;                 // この更新内の受付終端.
	float m_SwordParryContactSeconds;      // 成立した構え時刻.
	DirectX::XMFLOAT3 m_SwordParryOffset;   // 接触時に右刀を動かした量.
	float m_SwordParryReleaseElapsed;      // 接触補正を戻すまでの経過時間.
	bool m_HasPreviousParryBlade;          // 更新開始前から構えていたか.

	DirectX::XMFLOAT3 m_MoveVec;          // 現フレームの移動ベクトル.
	DirectX::XMFLOAT3 m_KnockBackVelocity; // ノックバック初速.
	float m_RunMoveSpeed;                 // 走り移動速度(単位/秒).
#if _DEBUG
	bool  m_IsRunAutoAnimSpeed; // 走りアニメ速度の自動連動.
	float m_RunManualAnimSpeed; // 手動倍率.
	float m_DebugRunAnimSpeed;  // 適用済み倍率の表示用.
#endif
	PlayerState::eID m_CurrentStateID; // 現在ステートID.
	Boss* m_pJustDodgeCounterTarget;    // 非所有. 参照前に現Serviceとの一致を確認する.
	float m_JustDodgeCounterElapsed;  // 回避反撃演出の経過時間.
	bool m_IsJustDodgeCounterPending; // 回避反撃演出の待機中.

	AttackIdentity m_LastParriedAttack;     // 最後にパリィした攻撃.
	std::uint32_t m_LastParriedAttackEndId; // パリィで無効化する攻撃IDの終端.
	std::map<const ColliderBase*, std::uint32_t> m_ProcessedHitAttackIds; // 相手ごとの処理済み攻撃ID.

	float m_ModelFrontOffsetDeg; // モデル正面の補正角(度). player.msknは-Z正面.

	// 回避入りの表示のみを補償する. 判定用Transformには反映しない.
	bool  m_IsDodgeYawCompare;  // 補正の有効状態.
	float m_DodgeYawOffsetRad;   // 表示用の補正角(ラジアン).
	float m_DodgeYawSeedRad;     // 補正開始時の角度(ラジアン).
	float m_DodgeYawElapsedSec;  // 補正開始からの経過時間(秒).

	bool m_IsCombatFootClearanceCompare; // 走りから攻撃への足沈み補正.
	bool m_IsRunAttackFootClearance;     // 直前の遷移がRunからAttack.
	bool m_IsIdleRunFootClearance;       // 直前の遷移がIdleからRun.
	bool m_IsRunIdleFootClearance;       // 直前の遷移がRunからIdle.
	bool m_IsRunEntryClearanceCompare;   // IdleからRunへの足沈み補正.
	bool m_IsRunStopClearanceCompare;    // RunからIdleへの足沈み補正.
#if _DEBUG
	bool m_FootIKDebugEnabled; // 足IKの有効状態(デバッグ用).
#endif

	int   m_Combo;           // 現在のコンボ数.
	float m_CurrentUltValue; // 必殺ゲージの現在値.
	float m_MaxUltValue;     // 必殺ゲージの最大値.

	// パリィ成立時のリアクション目標(CombatCoordinatorが設定し、Parryが消費する).
	bool m_HasParryReactionTarget;             // 目標の有無.
	DirectX::XMFLOAT3 m_ParryReactionTargetPos; // 目標位置.
	float m_ParryReactionTargetYawDeg;         // 目標の向き(度).
	float m_ParryReactionDuration;             // リアクション時間(秒).
};
