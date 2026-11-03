#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : ボスの咆哮と押し出しを行うステート.
	* @pattern   : State.
	**********************************************************************************/

	class Shout final : public BossStateBase
	{
	public:
		explicit Shout(Boss* pOwner) noexcept;
		~Shout() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// StateIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::Shout; }

	private:
		// 現在の段階に応じてクリップと所要時間を設定.
		void SelectClip();

	private:
		unsigned int m_Phase;  // 再生段階(0:予備動作、1:咆哮、2:後隙).
		float m_Elapsed;       // 現在の段階の経過時間(秒).
		float m_PhaseDuration; // 現在の段階の所要時間(秒).
	};
} // namespace BossState
