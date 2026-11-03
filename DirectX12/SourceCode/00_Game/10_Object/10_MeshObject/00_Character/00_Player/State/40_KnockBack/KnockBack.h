#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateBase.h"
#include "00_Game/70_Physics/PhysicsBody.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : 被弾時の吹き飛びと着地後の待機復帰.
	* @pattern   : State.
	**********************************************************************************/

	class KnockBack final : public PlayerStateBase
	{
	public:
		explicit KnockBack(Player* pOwner) noexcept;
		~KnockBack() override = default;

		void Enter() override;
		// ノックバック中は操作割り込み(Attack/Dodge/Parry)を受け付けない.
		void Update() override {}
		void LateUpdate() override;

		// ステートIDの設定.
		PlayerState::eID GetStateID() const noexcept override { return PlayerState::eID::KnockBack; }

	private:
		PhysicsBody m_Physics; // 吹き飛びの速度と重力・減衰.
	};

} // namespace PlayerState
