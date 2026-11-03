#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/State/EnemyStateBase.h"

namespace EnemyState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 敵の死亡ステート.
	* @pattern   : State.
	**********************************************************************************/

	class Dead final : public EnemyStateBase
	{
	public:
		explicit Dead(Enemy* pOwner) noexcept;
		~Dead() override = default;

		void Enter() override;

		// StateIDの設定.
		EnemyState::eID GetStateID() const noexcept override { return EnemyState::eID::Dead; }
	};

} // namespace EnemyState
