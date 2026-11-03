#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/13.
	* @brief     : ボスの待機ステート.
	* @pattern   : State.
	**********************************************************************************/

	class Idle final : public BossStateBase
	{
	public:
		explicit Idle(Boss* pOwner) noexcept;
		~Idle() override = default;

		void Enter() override;
		void Update() override;

		// StateIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::Idle; }
	};

} // namespace BossState
