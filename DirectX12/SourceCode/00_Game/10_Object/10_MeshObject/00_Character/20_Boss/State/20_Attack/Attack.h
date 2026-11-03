#pragma once

#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/13.
	* @brief     : ボスの後退から踏み込む攻撃ステート.
	* @pattern   : State.
	**********************************************************************************/

	class Attack final : public BossStateBase
	{
	public:
		explicit Attack(Boss* pOwner) noexcept;
		~Attack() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// StateIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::Attack; }

	private:
		float m_ElapsedTime;                   // 攻撃開始からの経過時間(秒).
		DirectX::XMFLOAT3 m_BackstepDirection; // 攻撃開始時の後退基準方向.
		DirectX::XMFLOAT3 m_LungeDirection;    // 踏み込み開始時に固定した方向.
		bool m_IsLungeCaptured;                // 踏み込み方向を固定済みか.
		bool m_IsRecovering;                   // 後隙のクリップを開始したか.
	};

} // namespace BossState
