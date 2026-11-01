#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateBase.h"

namespace BossState {

class Throwing final : public BossStateBase
{
public:
	explicit Throwing(Boss* pOwner) noexcept;
	~Throwing() override = default;
	BossState::eID GetStateID() const override { return BossState::eID::Throwing; }
	void Enter() override;
	void Update() override;
	void Exit() override;

private:
	enum class Phase { Charge, Throw, Recovery };
	void SelectClip(const char* Name);
	Phase m_Phase = Phase::Charge;
	float m_Elapsed = 0.0f;
	bool m_Launched = false;
};

}
