#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	class MoveContinue final : public BossStateBase
	{
	public:
		explicit MoveContinue(Boss* pOwner) noexcept;
		~MoveContinue() override = default;

		BossState::eID GetStateID() const override { return BossState::eID::MoveContinue; }

		void Enter() override;
		void Update() override;
		void Exit() override;

	private:
		enum class ePhase : unsigned char { Start, Run, Stop, Strafe };

		void PlayMovementClip(const char* ClipName, bool Loop, float Speed) const;
		void FaceTarget() const;

		ePhase m_Phase = ePhase::Start;
		double m_ElapsedTime = 0.0;
		float m_BaseAngle = 0.0f;
		float m_RotationAngle = 0.0f;
		float m_RotationDirection = 1.0f;
	};

} // namespace BossState
