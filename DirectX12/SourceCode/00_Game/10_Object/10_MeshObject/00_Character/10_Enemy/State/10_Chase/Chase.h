#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/State/EnemyStateBase.h"

namespace EnemyState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 敵の追跡ステート.
	* @pattern   : State.
	**********************************************************************************/

	class Chase final : public EnemyStateBase
	{
	public:
		explicit Chase(Enemy* pOwner) noexcept;
		~Chase() override = default;

		void Update() override;

		// StateIDの設定.
		EnemyState::eID GetStateID() const noexcept override { return EnemyState::eID::Chase; }
	};

} // namespace EnemyState
