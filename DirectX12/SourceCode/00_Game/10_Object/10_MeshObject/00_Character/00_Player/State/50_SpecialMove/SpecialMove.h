#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateBase.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/Combat.h"

namespace PlayerState {

	// 攻撃ヒットによる撃破シーケンスの入口。判定はMainScene側で行う。

	class SpecialMove final : public PlayerStateBase
	{
	public:
		explicit SpecialMove(Player* pOwner) noexcept;
		~SpecialMove() override = default;

		PlayerState::eID GetStateID() const override;

		void Enter() override;
		void Update() override;
		void LateUpdate() override;
		void Exit() override;

	private:
		float m_ElapsedTime = 0.0f; // Enterからの経過時間(秒).
		float m_PreviousClipTime = 0.0f;
		float m_CurrentClipTime = 0.0f;
		float m_TraceFrameDelta = 0.0f;
		Transform m_TraceFrameStart{};
		std::array<ColliderWindow, 1> m_ContactWindows{};
		std::string m_AnimationClip = "dual_sword_ue_special_combo5_fk_v1";
	};

} // namespace PlayerState
