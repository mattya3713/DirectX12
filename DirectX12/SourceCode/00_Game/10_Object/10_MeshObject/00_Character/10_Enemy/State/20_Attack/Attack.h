#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/State/EnemyStateBase.h"

namespace EnemyState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 敵の攻撃ステート.
	* @pattern   : State.
	**********************************************************************************/

	class Attack final : public EnemyStateBase
	{
	public:
		explicit Attack(Enemy* pOwner) noexcept;
		~Attack() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// StateIDの設定.
		EnemyState::eID GetStateID() const noexcept override { return EnemyState::eID::Attack; }

	private:
		float m_ElapsedTime; // 攻撃開始からの経過時間(秒).
	};

} // namespace EnemyState
