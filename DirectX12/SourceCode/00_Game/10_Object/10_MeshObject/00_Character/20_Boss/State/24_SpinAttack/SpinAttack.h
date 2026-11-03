#pragma once

#include <cstdint>

#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/13.
	* @brief     : ボスの2段回転攻撃ステート.
	* @pattern   : State.
	**********************************************************************************/

	class SpinAttack final : public BossStateBase
	{
	public:
		explicit SpinAttack(Boss* pOwner) noexcept;
		~SpinAttack() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// StateIDの設定.
		BossState::eID GetStateID() const noexcept override { return BossState::eID::SpinAttack; }

	private:
		float m_ElapsedTime;                    // 攻撃開始からの経過時間(秒).
		unsigned int m_ClipPhase;               // 再生段階(0:構え、1:回転、2:後隙).
		DirectX::XMFLOAT3 m_LungeDirections[2]; // 各段の踏み込み方向.
		float m_LungeDistances[2];              // 各段の踏み込み距離.
		bool m_IsLungeCaptured[2];              // 各段の踏み込み方向を固定済みか.
		std::uint32_t m_WindowIds[2];           // 各段の重複ヒット防止用ID.
	};

} // namespace BossState
