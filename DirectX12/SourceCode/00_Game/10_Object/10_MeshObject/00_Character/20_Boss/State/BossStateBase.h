#pragma once

#include "99_Utility/StateMachine/StateBase.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateID.h"

class Boss;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/13.
* @brief     : ボスステートの距離・角度計算と攻撃アニメーションの共通処理.
* @pattern   : State.
**********************************************************************************/

class BossStateBase : public StateBase<Boss>
{
public:
	explicit BossStateBase(Boss* pOwner) noexcept;
	~BossStateBase() override = default;

	// StateIDの設定.
	virtual BossState::eID GetStateID() const noexcept = 0;

protected:
	// 名前を指定してアニメーションを再生.
	void ApplyNamedClip(const char* ClipName) const;

	// 攻撃アニメーションを手動再生用に初期化.
	void BeginAttackClip(const char* ClipName) const;

	/**********************************************************
	* @brief      : 攻撃の進行時間に合わせてアニメーションを進める.
	* @param[in]  : Elapsed  攻撃開始からの経過時間(秒).
	* @param[in]  : Windup   予備動作の時間(秒).
	* @param[in]  : Active   攻撃判定の有効時間(秒).
	* @param[in]  : Recovery 後隙の時間(秒).
	* @param[in]  : CueStart 振り始めのアニメーション時刻(秒).
	* @param[in]  : CueEnd   振り終わりのアニメーション時刻(秒).
	**********************************************************/
	void DriveAttackAnimation(float Elapsed, float Windup, float Active, float Recovery, float CueStart, float CueEnd) const;

	// 閾値との比較に使う水平距離の2乗.
	float DistanceSqToTargetXZ() const noexcept;

	// ターゲットまでの水平距離.
	float DistanceToTargetXZ() const noexcept;

	// ターゲットへ向く角度(度).
	float AngleToTargetDeg() const noexcept;

	// Bossの設定.
	Boss* GetBoss() const noexcept { return m_pOwner; }
};
