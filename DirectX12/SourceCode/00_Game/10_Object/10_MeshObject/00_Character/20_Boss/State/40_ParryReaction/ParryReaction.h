#pragma once

#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/13.
	* @brief     : パリィ直後の静止と、攻撃種別に応じた被弾・怯みの再生.
	**********************************************************************************/

	class ParryReaction final : public BossStateBase
	{
	public:
		ParryReaction(Boss* pOwner, const DirectX::XMFLOAT3& TargetPosition, float TargetYawDeg, float Duration,
			bool DelayedReaction = false, const char* pPauseClip = nullptr, float PauseSeconds = 0.0f) noexcept;
		~ParryReaction() override = default;

		BossState::eID GetStateID() const override { return BossState::eID::ParryReaction; }

		void Enter() override;
		void Update() override;
		void Exit() override;

	private:
		enum class Phase { Freeze, Impact, Stagger, Recover, Finished };
		void UpdateAnimation(float Delta);
		void SelectAnimation(const char* pClipName, float Speed);

		DirectX::XMFLOAT3 m_StartPosition {};    // Enter時点のBoss位置(補間の始点).
		DirectX::XMFLOAT3 m_TargetPosition;      // 補間の終点(CombatCoordinator計算値).
		float m_TargetYawDeg;                    // 目標Yaw角(度).
		float m_Duration;                        // 位置合わせと最低硬直の時間(秒).
		float m_ElapsedTime = 0.0f;              // Enterからの経過時間(秒).
		bool m_IsDelayedReaction;
		const char* m_pPauseClip;
		float m_PauseSeconds;
		Phase m_Phase = Phase::Freeze;
		float m_PhaseElapsed = 0.0f;
		float m_AnimationDuration = 0.0f;
		float m_AnimationSpeed = 1.0f;
		DirectX::XMFLOAT3 m_KnockBackVelocity { 0.0f, 0.0f, 0.0f }; // 硬直中のヒットで受けた吹き飛び残速(減衰しながら位置へ加算. 水平のみ).
	};

} // namespace BossState
