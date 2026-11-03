#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : ボスの互換用攻撃ステート. 通常AIの行動選択には含めない.
	* @pattern   : State.
	**********************************************************************************/

	class Attack2 final : public BossStateBase
	{
	public:
		explicit Attack2(Boss* pOwner) noexcept;
		~Attack2() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// StateIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::Attack2; }

	private:
		float m_ElapsedTime; // 攻撃開始からの経過時間(秒).
	};

} // namespace BossState
