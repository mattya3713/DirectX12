#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/13.
	* @brief     : 攻撃・被弾判定を止めてラグドールへ移る死亡ステート.
	* @pattern   : State.
	**********************************************************************************/

	class Dead final : public BossStateBase
	{
	public:
		explicit Dead(Boss* pOwner) noexcept;
		~Dead() override = default;

		void Enter() override;

		// ステートIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::Dead; }
	};

} // namespace BossState
