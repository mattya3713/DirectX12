#pragma once

#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/Combat.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 元の構えと成功後の切り返し. 成立した攻撃だけ被弾を無視する.
	* @pattern   : State.
	**********************************************************************************/

	class Parry final : public Combat
	{
	public:
		explicit Parry(Player* pOwner) noexcept;
		~Parry() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// ステートIDの設定.
		PlayerState::eID GetStateID() const noexcept override { return PlayerState::eID::Parry; }

	private:
		float m_ElapsedTime;  // 構えてからの経過時間(秒).
		float m_ClipDuration; // モーションの長さ(秒).

		bool m_IsReleasing;      // 構えを解除中か.
		float m_ReleaseElapsed;  // 解除開始からの経過時間(秒).

		bool m_IsReacting;            // 成功時の切り返しを再生中か.
		bool m_IsCounterQueued;       // 接触中に受け付けた反撃入力.
		float m_ReactionElapsedTime;  // 切り返し開始からの経過時間(秒).

		DirectX::XMFLOAT3 m_ReactionStartPos; // 切り返しの開始位置.
	};

} // namespace PlayerState
