#pragma once

#include <cstdint>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : ボスの投擲ステート.
* @pattern   : State.
**********************************************************************************/

class Throwing final : public BossStateBase
{
public:
	explicit Throwing(Boss* pOwner) noexcept;
	~Throwing() override = default;

	void Enter() override;
	void Update() override;
	void Exit() override;

	// StateIDの設定.
	BossState::eID GetStateID() const noexcept override { return BossState::eID::Throwing; }

private:
	enum class Phase : uint8_t
	{
		Charge = 0,
		Throw,
		Recovery,
		_MAX
	};

	// 攻撃クリップを切り替え、段階の経過時間を戻す.
	void SelectClip(const char* Name);

private:
	Phase m_Phase;     // 投擲の進行段階.
	float m_Elapsed;   // 現在の段階の経過時間(秒).
	bool m_IsLaunched; // 今回の投擲を発射済みか.
};

} // namespace BossState
