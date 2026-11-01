#pragma once

#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/Combat.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 元の構えと成功後の切り返し. 成立した攻撃だけ被弾を無視する.
	**********************************************************************************/

	class Parry final : public Combat
	{
	public:
		explicit Parry(Player* pOwner) noexcept;
		~Parry() override = default;

		PlayerState::eID GetStateID() const override { return PlayerState::eID::Parry; }
		// JSON設定は使わない(ColliderWindowsも持たない. SenzanのParryも未使用).

		void Enter() override;
		void Update() override;
		void Exit() override;

	private:
		float m_ElapsedTime = 0.0f; // 構えてからの経過時間.
		float m_ClipDuration = 0.0f;
		bool m_IsReleasing = false;
		float m_ReleaseElapsed = 0.0f;

		// パリィ成立リアクション用(Player::HasParryReactionTarget()がtrueの間だけ使う).
		bool              m_IsReacting         = false;
		float             m_ReactionElapsedTime = 0.0f;
		DirectX::XMFLOAT3 m_ReactionStartPos   {};
	};

} // namespace PlayerState
