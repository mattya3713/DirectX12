#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {
	class Shout final : public BossStateBase
	{
	public:
		explicit Shout(Boss* pOwner) noexcept;
		~Shout() override = default;
		BossState::eID GetStateID() const override { return BossState::eID::Shout; }
		void Enter() override;
		void Update() override;
		void Exit() override;
	private:
		void SelectClip();
		unsigned int m_Phase = 0;
		float m_Elapsed = 0.0f;
		float m_PhaseDuration = 0.0f;
	};
}
