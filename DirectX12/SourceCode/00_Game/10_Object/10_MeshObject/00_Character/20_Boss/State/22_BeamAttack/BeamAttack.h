#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	class BeamAttack final : public BossStateBase
	{
	public:
		explicit BeamAttack(Boss* pOwner) noexcept;
		~BeamAttack() override = default;

		BossState::eID GetStateID() const override { return BossState::eID::BeamAttack; }

		void Enter() override;
		void Update() override;
		void Exit() override;

	private:
		float m_ElapsedTime = 0.0f;
		unsigned int m_ClipPhase = 0;
	};

} // namespace BossState
