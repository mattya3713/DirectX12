#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"
#include <DirectXMath.h>
#include <cstdint>

namespace BossState {

	class SpinAttack final : public BossStateBase
	{
	public:
		explicit SpinAttack(Boss* pOwner) noexcept;
		~SpinAttack() override = default;

		BossState::eID GetStateID() const override { return BossState::eID::SpinAttack; }

		void Enter() override;
		void Update() override;
		void Exit() override;

	private:
		float m_ElapsedTime = 0.0f;
		unsigned int m_ClipPhase = 0;
		DirectX::XMFLOAT3 m_LungeDirections[2]{};
		float m_LungeDistances[2]{};
		bool m_LungeCaptured[2]{};
		std::uint32_t m_WindowIds[2]{};
	};

} // namespace BossState
