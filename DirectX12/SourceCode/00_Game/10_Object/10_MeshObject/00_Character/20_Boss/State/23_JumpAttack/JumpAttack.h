#pragma once

#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : 跳躍から着地時の踏みつけへつなぐステート.
	* @pattern   : State.
	**********************************************************************************/
	class JumpAttack final : public BossStateBase
	{
	public:
		explicit JumpAttack(Boss* pOwner) noexcept;
		~JumpAttack() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// ステートIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::JumpAttack; }

	private:
		float m_ElapsedTime;    // 経過時間(秒).
		float m_StartHeight;    // 開始時の高さ.
		float m_PrevHeight;     // 前フレームの跳躍高さ.
		float m_AirClipSeconds; // 空中モーションの長さ(秒).

		DirectX::XMFLOAT3 m_LeapOffset; // 踏みつけ先までの水平移動量.

		unsigned int m_ClipPhase; // モーション区間(予備動作・空中・着地).
		bool m_IsTargetCaptured; // 踏みつけ先を確定済みか.
	};

} // namespace BossState
