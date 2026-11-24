#pragma once

#include <array>
#include <cmath>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateID.h"

namespace LegacyBossDecision {
	inline constexpr float Space = 1.36f / 3.0f;
	inline constexpr float NearRange = 15.0f * Space;
	inline constexpr float StrafeRadius = 20.0f * Space;
	inline constexpr float ApproachSpeed = 10.0f * Space;
	inline constexpr float AttackDelay = 0.5f;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : ボスの行動と距離ごとの選択重み.
	**********************************************************************************/
	struct Choice final
	{
		BossState::eID State; // 選択する行動.
		float NearWeight;     // 近距離での重み.
		float MidWeight;      // 中距離での重み.
	};

	// 旧BossMoveState.jsonを基準に、近距離は回転攻撃の重みを咆哮と跳び掛かりへ分ける.
	inline constexpr std::array<Choice, 8> Choices{{
		{ BossState::eID::JumpOnly, 7.586876392364502f, 12.902254104614258f },
		{ BossState::eID::Shout, 11.719817876815796f, 15.451804161071777f },
		{ BossState::eID::Attack, 19.128469467163086f, 0.0f },
		{ BossState::eID::SpinAttack, 41.17408752441406f, 0.0f },
		{ BossState::eID::JumpAttack, 13.7427361011505127f, 35.06132125854492f },
		{ BossState::eID::Throwing, 0.0f, 15.803999900817871f },
		{ BossState::eID::BeamAttack, 2.321005344390869f, 20.780622482299805f },
		{ BossState::eID::MoveContinue, 4.327000141143799f, 0.0f }
	}};

	/**********************************************************
	* @brief     : 距離に応じた重みで次の行動を選ぶ.
	* @param[in] : Distance   プレイヤーとの距離.
	* @param[in] : UnitSample 0以上1以下の抽選値.
	* @return    : BossState::eID 選択した行動. 入力が無効な場合はNone.
	**********************************************************/
	inline BossState::eID Select(float Distance, float UnitSample) noexcept
	{
		if (!std::isfinite(Distance) || Distance < 0.0f || !std::isfinite(UnitSample) ||
			UnitSample < 0.0f || UnitSample > 1.0f) { return BossState::eID::None; }
		const bool is_near{ Distance < NearRange };
		double total{};
		for (const Choice& choice : Choices) { total += is_near ? choice.NearWeight : choice.MidWeight; }
		if (total <= 0.0) { return BossState::eID::None; }
		const double point{ total * UnitSample };
		double accumulated{};
		for (const Choice& choice : Choices)
		{
			const float weight{ is_near ? choice.NearWeight : choice.MidWeight };
			if (weight <= 0.0f) { continue; }
			accumulated += weight;
			if (point <= accumulated) { return choice.State; }
		}
		return BossState::eID::None;
	}
}
