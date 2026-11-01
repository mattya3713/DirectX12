#pragma once

#include "00_Game/40_Collision/00_Core/ColliderBase.h"

struct AttackIdentity final
{
	const ColliderBase* Source = nullptr;
	std::uint32_t ActivationId = 0;

	static AttackIdentity From(const ColliderBase* Collider, std::uint32_t Id) noexcept
	{
		return { Collider ? Collider->GetAttackSource() : nullptr, Collider ? Id : 0 };
	}
	bool Matches(const ColliderBase* Collider, std::uint32_t Id) const noexcept
	{
		return Source && Collider && ActivationId != 0 && ActivationId == Id && Source == Collider->GetAttackSource();
	}
	bool MatchesThrough(const ColliderBase* Collider, std::uint32_t Id, std::uint32_t LatestId) const noexcept
	{
		return Source && Collider && ActivationId != 0 && Id >= ActivationId && Id <= LatestId &&
			Source == Collider->GetAttackSource();
	}
};
