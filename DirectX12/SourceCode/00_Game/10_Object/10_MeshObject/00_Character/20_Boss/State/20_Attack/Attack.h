#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"
#include <DirectXMath.h>

namespace BossState {

	class Attack final : public BossStateBase
	{
	public:
		explicit Attack(Boss* pOwner) noexcept;
		~Attack() override = default;

		BossState::eID GetStateID() const override { return BossState::eID::Attack; }

		void Enter() override;
		void Update() override;
		void Exit() override;

	private:
		float m_ElapsedTime = 0.0f;
		DirectX::XMFLOAT3 m_BackstepDirection{};
		DirectX::XMFLOAT3 m_LungeDirection{};
		bool m_LungeCaptured = false;
		bool m_IsRecovering = false;
	};

} // namespace BossState
