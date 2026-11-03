#pragma once

#include <cstdint>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/13.
	* @brief     : 間合いを調整し、距離に応じて次の行動を選ぶ.
	* @pattern   : State.
	**********************************************************************************/

	class Move final : public BossStateBase
	{
	public:
		explicit Move(Boss* pOwner) noexcept;
		~Move() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// StateIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::Move; }

	private:
		enum class ePhase : uint8_t
		{
			Start = 0,
			Run,
			Stop,
			Strafe,
			_MAX
		};

		/**********************************************************
		* @brief     : 移動アニメーションの再生条件を設定.
		* @param[in] : Name  クリップ名.
		* @param[in] : Loop  ループ再生するか.
		* @param[in] : Speed 再生速度の倍率.
		**********************************************************/
		void PlayMovementClip(const char* Name, bool Loop, float Speed) const;

		// 再生中のクリップが終端に達したか.
		bool IsClipFinished() const noexcept;

		// ターゲットへ向き直る.
		void FaceTarget() const;

	private:
		ePhase m_Phase;                // 移動の進行段階.
		float m_AttackDecisionElapsed; // 次の行動を選ぶまでの経過時間(秒).
		float m_BaseAngle;             // 横移動の基準角度(ラジアン).
		float m_RotationAngle;         // 基準からの回転角度(ラジアン).
		float m_RotationDirection;     // 横移動の回転方向.
	};

} // namespace BossState
