#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/13.
	* @brief     : 間合いを調整し、距離に応じて次の行動を選ぶ.
	**********************************************************************************/

	class Move final : public BossStateBase
	{
	public:
		explicit Move(Boss* pOwner) noexcept;
		~Move() override = default;

		BossState::eID GetStateID() const override { return BossState::eID::Move; }

		void Enter() override;
		void Update() override;
		void Exit() override;

	private:
		enum class ePhase { Start, Run, Stop, Strafe };
		void PlayMovementClip(const char* Name, bool Loop, float Speed) const;
		bool IsClipFinished() const;
		void FaceTarget() const;

		ePhase m_Phase = ePhase::Start;
		float m_AttackDecisionElapsed = 0.0f;
		float m_BaseAngle = 0.0f;
		float m_RotationAngle = 0.0f;
		float m_RotationDirection = 1.0f;
	};

} // namespace BossState
