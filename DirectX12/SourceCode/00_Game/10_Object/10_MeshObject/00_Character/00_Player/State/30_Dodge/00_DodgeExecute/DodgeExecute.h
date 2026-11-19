#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/30_Dodge/DodgeBase.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/ComboInputBuffer.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/ActionTimelineSettings.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 通常回避と、成立後にボスを向いて動けるジャスト回避.
	* @pattern   : State.
	**********************************************************************************/

	class DodgeExecute final : public DodgeBase
	{
	public:
		explicit DodgeExecute(Player* pOwner) noexcept;
		~DodgeExecute() override = default;

		void Enter() override;
		void Exit() override;
		void Update() override;
		void LateUpdate() override;

		// ステートIDの設定.
		PlayerState::eID GetStateID() const noexcept override { return PlayerState::eID::DodgeExecute; }

	private:
		// 無敵中に敵の攻撃とのすれ違いを判定.
		void CheckJustDodge();

		// ジャスト回避のモーションを開始.
		void EnterJustDodge();

		// ジャスト回避中の移動量を算出.
		void UpdateJustDodgeMovement();

		// ジャスト回避中にボスへ正対.
		void AimJustDodgeAtBoss();

		// 三種の先行入力バッファを消去.
		void ClearInputBuffers() noexcept;

	private:
		ActionTimelineSettings::Tracks m_Tracks; // 通常回避の開始時に確定した設定.
		float m_TraveledDistance;   // 通常回避の移動済み距離(記録のみ).
		bool  m_IsJustDodgeJudged;  // この回避でジャスト回避が成立済みか.

		ComboInputBuffer m_AttackInputBuffer; // 攻撃の先行入力.
		ComboInputBuffer m_ParryInputBuffer;  // パリィの先行入力.
		ComboInputBuffer m_DodgeInputBuffer;  // 回避の先行入力.
	};

} // namespace PlayerState
