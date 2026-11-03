#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/30_Dodge/DodgeBase.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/ComboInputBuffer.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 通常回避と、成立後にボスを向いて動けるジャスト回避.
	**********************************************************************************/

	class DodgeExecute final : public DodgeBase
	{
	public:
		explicit DodgeExecute(Player* pOwner) noexcept;
		~DodgeExecute() override = default;

		PlayerState::eID GetStateID() const override { return PlayerState::eID::DodgeExecute; }

		void Enter() override;
		void Exit() override;
		void Update() override;
		void LateUpdate() override;

	private:
		// 無敵中のJustDodge成立判定(敵攻撃判定との至近距離すれ違いを検出する).
		void CheckJustDodge();
		void EnterJustDodge();
		void UpdateJustDodgeMovement();
		void AimJustDodgeAtBoss();

		float m_TraveledDistance = 0.0f; // イージングで進んだ距離(m_Distanceに達したら終了).
		bool  m_IsJustDodgeJudged = false; // この回避中にJustDodge判定済みか(1回の回避で1回だけ判定する).
		ComboInputBuffer m_AttackInputBuffer;
		ComboInputBuffer m_ParryInputBuffer;
		ComboInputBuffer m_DodgeInputBuffer;
	};

} // namespace PlayerState
