#pragma once

#include <cstdint>

#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/13.
	* @brief     : パリィ直後の静止と、攻撃種別に応じた被弾・怯みの再生.
	* @pattern   : State.
	**********************************************************************************/

	class ParryReaction final : public BossStateBase
	{
	public:
		static constexpr float DEFAULT_FREEZE_SECONDS{ 0.3f }; // 従来パリィの静止時間.

	public:
		/**********************************************************
		* @brief     : パリィ後の位置合わせとリアクションを設定.
		* @param[in] : pOwner          所有するボス.
		* @param[in] : TargetPosition  位置合わせの目標位置.
		* @param[in] : TargetYawDeg    目標角度(度).
		* @param[in] : Duration        位置合わせと最低硬直の時間(秒).
		* @param[in] : DelayedReaction 怯み・復帰まで再生するか.
		* @param[in] : pPauseClip      静止するクリップ(非所有. nullptrなら現在のクリップ).
		* @param[in] : PauseSeconds    クリップの静止位置(秒).
		* @param[in] : FreezeSeconds   反動から被弾クリップへ移るまでの実時間(秒).
		**********************************************************/
		ParryReaction(Boss* pOwner, const DirectX::XMFLOAT3& TargetPosition, float TargetYawDeg, float Duration,
			bool DelayedReaction = false, const char* pPauseClip = nullptr, float PauseSeconds = 0.0f,
			float FreezeSeconds = DEFAULT_FREEZE_SECONDS) noexcept;
		~ParryReaction() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// ステートIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::ParryReaction; }

	private:
		// 静止から復帰までの区間.
		enum class Phase : uint8_t { Freeze = 0, Impact, Stagger, Recover, Finished, _MAX };

		// リアクションの再生を進める.
		void UpdateAnimation(float Delta);

		/**********************************************************
		* @brief     : リアクションのモーションを選択.
		* @param[in] : pClipName クリップ名.
		* @param[in] : Speed     再生速度の倍率.
		**********************************************************/
		void SelectAnimation(const char* pClipName, float Speed);

	private:
		DirectX::XMFLOAT3 m_StartPosition;  // 位置合わせの始点.
		DirectX::XMFLOAT3 m_TargetPosition; // 位置合わせの終点.

		float m_TargetYawDeg; // 目標角度(度).
		float m_Duration;     // 位置合わせと最低硬直の時間(秒).
		float m_ElapsedTime;  // 経過時間(秒).

		bool m_IsDelayedReaction; // 被弾後に怯み・復帰まで再生するか.
		const char* m_pPauseClip; // 接触時に静止するクリップ(非所有、nullptrなら現在のクリップ).

		float m_PauseSeconds;      // クリップの静止位置(秒).
		float m_FreezeSeconds;     // 反動まで含めた静止クリップの再生時間(秒).
		Phase m_Phase;             // リアクション区間.
		float m_PhaseElapsed;      // 区間内の経過時間(秒).
		float m_AnimationDuration; // モーションの長さ(秒).
		float m_AnimationSpeed;    // 再生速度の倍率.

		DirectX::XMFLOAT3 m_KnockBackVelocity; // 硬直中に受けた水平吹き飛びの残速.
	};

} // namespace BossState
