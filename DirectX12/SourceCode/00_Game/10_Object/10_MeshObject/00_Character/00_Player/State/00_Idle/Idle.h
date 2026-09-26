#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateBase.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/10.
	* @brief     : プレイヤーの待機ステート. 移動入力が入るとRunへ遷移する.
	**********************************************************************************/

	class Idle final : public PlayerStateBase
	{
	public:
		explicit Idle(Player* pOwner) noexcept;
		~Idle() override = default;

		PlayerState::eID GetStateID() const override { return PlayerState::eID::Idle; }

		void Enter() override;
		void Update() override;

	private:
		float m_ElapsedTime = 0.0f; // Idle突入からの経過時間(秒).
		float m_PreviousBobOffset = 0.0f; // 直前フレームで加えたY方向の揺れ量(差分計算用).
	};

} // namespace PlayerState
