#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateBase.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/10.
	* @brief     : プレイヤーの走りステート.
	**********************************************************************************/

	class Run final : public PlayerStateBase
	{
	public:
		explicit Run(Player* pOwner) noexcept;
		~Run() override = default;

		PlayerState::eID GetStateID() const override { return PlayerState::eID::Run; }

		void Enter() override;
		void Update() override;
		void LateUpdate() override;
		void Exit() override;

	private:
		// カメラ基準の入力から移動量を算出.
		void CalculateMoveVec();
	};

} // namespace PlayerState
