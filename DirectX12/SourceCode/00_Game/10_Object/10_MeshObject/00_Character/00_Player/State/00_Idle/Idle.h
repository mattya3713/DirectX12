#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateBase.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/10.
	* @brief     : プレイヤーの待機ステート.
	* @pattern   : State.
	**********************************************************************************/

	class Idle final : public PlayerStateBase
	{
	public:
		explicit Idle(Player* pOwner) noexcept;
		~Idle() override = default;

		void Enter() override;
		void Update() override;

		// StateIDの設定.
		PlayerState::eID GetStateID() const noexcept override { return PlayerState::eID::Idle; }

	private:
		float m_ElapsedTime;       // 待機開始からの経過時間(秒).
		float m_PreviousBobOffset; // 前フレームで加えた上下の揺れ量.
	};

} // namespace PlayerState
