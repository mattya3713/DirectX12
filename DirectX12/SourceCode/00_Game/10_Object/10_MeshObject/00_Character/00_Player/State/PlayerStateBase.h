#pragma once

#include "99_Utility/StateMachine/StateBase.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateID.h"

class Player;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : プレイヤーのステート共通処理.
* @pattern   : State.
**********************************************************************************/

class PlayerStateBase : public StateBase<Player>
{
public:
	explicit PlayerStateBase(Player* pOwner) noexcept;
	~PlayerStateBase() override = default;

	void LateUpdate() override;

	// StateIDの設定.
	virtual PlayerState::eID GetStateID() const noexcept = 0;

protected:
	// 名前を指定してアニメーションを再生.
	void ApplyNamedClip(const char* ClipName) const;

	// 戦闘入力で遷移したらtrueを返す. 遷移後は呼出し側の更新を終える.
	bool TryStartCombatAction() const;

	// Playerの設定.
	Player* GetPlayer() const noexcept { return m_pOwner; }
};
