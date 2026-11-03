#pragma once

#include <cstdint>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 相手へ接近してから周囲を回り込むステート.
	* @pattern   : State.
	**********************************************************************************/
	class MoveContinue final : public BossStateBase
	{
	public:
		explicit MoveContinue(Boss* pOwner) noexcept;
		~MoveContinue() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// ステートIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::MoveContinue; }

	private:
		// 接近から回り込みまでの区間.
		enum class ePhase : uint8_t { Start = 0, Run, Stop, Strafe, _MAX };

		/**********************************************************
		* @brief     : 移動モーションを再生.
		* @param[in] : ClipName クリップ名.
		* @param[in] : Loop     ループするか.
		* @param[in] : Speed    再生速度の倍率.
		**********************************************************/
		void PlayMovementClip(const char* ClipName, bool Loop, float Speed) const;

		// 相手へ正対.
		void FaceTarget() const;

	private:
		ePhase m_Phase;       // 移動区間.
		double m_ElapsedTime; // 経過時間(秒).

		float m_BaseAngle;         // 回り込みの開始角度(ラジアン).
		float m_RotationAngle;     // 開始角度からの回転量(ラジアン).
		float m_RotationDirection; // 回転方向の符号.
	};

} // namespace BossState
