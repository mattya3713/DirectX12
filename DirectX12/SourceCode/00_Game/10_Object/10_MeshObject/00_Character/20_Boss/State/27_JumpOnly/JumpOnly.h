#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossJumpOnly.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : ボスの消失・再出現から着地攻撃までを扱うステート.
	* @pattern   : State.
	**********************************************************************************/

	class JumpOnly final : public BossStateBase
	{
	public:
		explicit JumpOnly(Boss* pOwner) noexcept;
		~JumpOnly() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// StateIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::JumpOnly; }

	private:
		// ターゲットへ向き直る.
		void FaceTarget() const;

		// 攻撃クリップを選択. 再生時間が不正なら例外.
		void SelectClip(const char* Name) const;

	private:
		float m_Elapsed;                   // 攻撃開始からの経過時間(秒).
		float m_Floor;                     // 攻撃開始時の床の高さ.
		bool m_IsLandingCaptured;          // 着地点を固定済みか.
		LegacyBossJumpOnly::Phase m_Phase; // 再生中の段階.
		DirectX::XMFLOAT3 m_Landing;       // 落下開始時に固定した着地点.
	};
} // namespace BossState
