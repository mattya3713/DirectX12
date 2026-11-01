#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossJumpOnly.h"

namespace BossState {
	class JumpOnly final : public BossStateBase
	{
	public:
		explicit JumpOnly(Boss* pOwner) noexcept;
		~JumpOnly() override = default;
		BossState::eID GetStateID() const override { return BossState::eID::JumpOnly; }
		void Enter() override;
		void Update() override;
		void Exit() override;
	private:
		void FaceTarget();
		void SelectClip(const char* Name);
		float m_Elapsed = 0.0f;
		float m_Floor = 0.0f;
		bool m_LandingCaptured = false;
		LegacyBossJumpOnly::Phase m_Phase = LegacyBossJumpOnly::Phase::Windup;
		DirectX::XMFLOAT3 m_Landing{};
	};
}
