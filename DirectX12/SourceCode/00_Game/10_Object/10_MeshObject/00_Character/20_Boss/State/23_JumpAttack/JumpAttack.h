#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"
#include <DirectXMath.h>

namespace BossState {

	class JumpAttack final : public BossStateBase
	{
	public:
		explicit JumpAttack(Boss* pOwner) noexcept;
		~JumpAttack() override = default;

		BossState::eID GetStateID() const override { return BossState::eID::JumpAttack; }

		void Enter() override;
		void Update() override;
		void Exit() override;

	private:
		float m_ElapsedTime = 0.0f;
		float m_StartHeight = 0.0f;
		float m_PrevHeight = 0.0f;
		float m_AirClipSeconds = 0.0f;
		DirectX::XMFLOAT3 m_LeapOffset{};
		unsigned int m_ClipPhase = 0;
		bool m_TargetCaptured = false;
	};

} // namespace BossState
