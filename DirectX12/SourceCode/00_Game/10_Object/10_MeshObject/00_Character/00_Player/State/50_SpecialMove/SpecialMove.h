#pragma once

#include <array>
#include <string>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateBase.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/Combat.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : 必殺技の初撃と両剣の判定軌跡を管理するステート.
	* @pattern   : State.
	**********************************************************************************/

	class SpecialMove final : public PlayerStateBase
	{
	public:
		explicit SpecialMove(Player* pOwner) noexcept;
		~SpecialMove() override = default;

		void Enter() override;
		void Update() override;
		void LateUpdate() override;
		void Exit() override;

		// ステートIDの設定.
		PlayerState::eID GetStateID() const noexcept override { return PlayerState::eID::SpecialMove; }

	private:
		float m_ElapsedTime;      // ステート開始からの経過時間(秒).
		float m_PreviousClipTime; // 前フレームのクリップ時刻(秒).
		float m_CurrentClipTime;  // 今フレームのクリップ時刻(秒).
		float m_TraceFrameDelta;  // 軌跡を補間するフレームの経過時間(秒).

		Transform m_TraceFrameStart; // 軌跡を補間する開始姿勢.

		std::array<ColliderWindow, 1> m_ContactWindows; // 初撃の判定区間.

		std::string m_AnimationClip; // 必殺技のクリップ名.
	};

} // namespace PlayerState
