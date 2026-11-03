#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/Combat.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 攻撃コンボ3段目. コンボ入力が続く限り1段目へループする.
	* @pattern   : State.
	**********************************************************************************/

	class AttackCombo_2 final : public Combat
	{
	public:
		explicit AttackCombo_2(Player* pOwner) noexcept;
		~AttackCombo_2() override = default;

		void Enter() override;
		void Update() override;

		// ステートIDの設定.
		PlayerState::eID GetStateID() const noexcept override { return PlayerState::eID::AttackCombo_2; }

		// 設定ファイル名の設定.
		std::string GetSettingsFileName() const override { return "Data\\Json\\Player\\AttackCombo\\AttackCombo_2.json"; }

	private:
		bool m_IsHitPushDone; // 最初の命中による押し込みを適用済みか.
	};

} // namespace PlayerState
