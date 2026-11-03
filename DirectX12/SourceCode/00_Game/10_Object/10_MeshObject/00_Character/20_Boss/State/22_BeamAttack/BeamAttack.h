#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/13.
	* @brief     : ボスのレーザー攻撃ステート.
	* @pattern   : State.
	**********************************************************************************/

	class BeamAttack final : public BossStateBase
	{
	public:
		explicit BeamAttack(Boss* pOwner) noexcept;
		~BeamAttack() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// StateIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::BeamAttack; }

	private:
		float m_ElapsedTime;      // 攻撃開始からの経過時間(秒).
		unsigned int m_ClipPhase; // 再生段階(0:予備動作、1:発射、2:後隙).
	};

} // namespace BossState
