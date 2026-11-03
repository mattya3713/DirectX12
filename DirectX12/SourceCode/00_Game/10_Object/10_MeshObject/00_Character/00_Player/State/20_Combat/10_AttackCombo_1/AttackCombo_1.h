#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/Combat.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 攻撃コンボ2段目.
	* @pattern   : State.
	**********************************************************************************/

	class AttackCombo_1 final : public Combat
	{
	public:
		explicit AttackCombo_1(Player* pOwner) noexcept;
		~AttackCombo_1() override = default;

		void Enter() override;
		void Update() override;

		// ステートIDの設定.
		PlayerState::eID GetStateID() const noexcept override { return PlayerState::eID::AttackCombo_1; }

		// 設定ファイル名の設定.
		std::string GetSettingsFileName() const override { return "Data\\Json\\Player\\AttackCombo\\AttackCombo_1.json"; }
	};

} // namespace PlayerState
