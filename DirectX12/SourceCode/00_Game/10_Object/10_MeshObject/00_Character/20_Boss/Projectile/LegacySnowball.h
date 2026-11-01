#pragma once

#include "00_Game/10_Object/00_Base/GameObject.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"
#include <memory>

class MmdlActor;
class MmdlRenderer;

class LegacySnowball final : public GameObject
{
public:
	enum class Phase { Inactive, Flight, Returning, Falling, Breaking, Fading };

	explicit LegacySnowball(MmdlRenderer& Renderer);
	~LegacySnowball() override;

	bool Launch(const DirectX::XMFLOAT3& Spawn, const DirectX::XMFLOAT3& Target);
	bool TryReflect() noexcept;
	void Cancel() noexcept;
	void Update() override;
	void Draw() override;

	bool IsActive() const noexcept { return m_Phase != Phase::Inactive; }
	bool IsBroken() const noexcept { return m_IsBroken; }
	Phase GetPhase() const noexcept { return m_Phase; }
	float GetOpacity() const noexcept { return m_Opacity; }
	float GetElapsed() const noexcept { return m_Elapsed; }
	const DirectX::XMFLOAT3& GetSpawn() const noexcept { return m_Spawn; }
	const DirectX::XMFLOAT3& GetTarget() const noexcept { return m_Target; }
	const DirectX::XMFLOAT3& GetReturnFrom() const noexcept { return m_ReturnFrom; }
	const CapsuleCollider& GetAttackCollider() const noexcept { return m_AttackCollider; }

private:
	void BeginBreak();
	bool ProcessContacts();
	void UpdateVisual();

	// 消失後も保持し、発射や接触の途中でGPU資源を解放しない.
	std::unique_ptr<MmdlActor> m_upNormal;
	std::unique_ptr<MmdlActor> m_upBroken;
	CapsuleCollider m_AttackCollider;
	Phase m_Phase = Phase::Inactive;
	DirectX::XMFLOAT3 m_Spawn{};
	DirectX::XMFLOAT3 m_Target{};
	DirectX::XMFLOAT3 m_ReturnFrom{};
	float m_Elapsed = 0.0f;
	float m_VisualElapsed = 0.0f;
	float m_BreakDuration = 0.0f;
	float m_Opacity = 0.0f;
	bool m_IsBroken = false;
	bool m_LandingReached = false;
};
