#include "00_Game/60_Combat/AttackIdentity.h"

class TestCollider final : public ColliderBase
{
public:
	TestCollider() noexcept : ColliderBase{ nullptr } {}
	CollisionInfo CheckCollision(const ColliderBase&) const override { return {}; }
	eShapeType GetShapeType() const noexcept override { return eShapeType::Sphere; }
	float GetBoundRadius() const noexcept override { return 0.0f; }

protected:
	CollisionInfo DispatchCollision(const BoxCollider&) const override { return {}; }
	CollisionInfo DispatchCollision(const CapsuleCollider&) const override { return {}; }
	CollisionInfo DispatchCollision(const SphereCollider&) const override { return {}; }
};

int main()
{
	TestCollider source{};
	TestCollider other{};
	TestCollider child{};
	child.SetAttackSource(&source);

	const AttackIdentity empty = AttackIdentity::From(nullptr, 9);
	if (empty.Source || empty.ActivationId != 0 || empty.Matches(&source, 9)) { return 1; }

	const AttackIdentity attack = AttackIdentity::From(&child, 10);
	if (attack.Source != &source || attack.ActivationId != 10) { return 2; }
	if (!attack.Matches(&source, 10) || !attack.Matches(&child, 10)) { return 3; }
	if (attack.Matches(&other, 10) || attack.Matches(&source, 11) || attack.Matches(nullptr, 10)) { return 4; }
	if (!attack.MatchesThrough(&child, 10, 12) || !attack.MatchesThrough(&source, 12, 12)) { return 5; }
	if (attack.MatchesThrough(&source, 9, 12) || attack.MatchesThrough(&source, 13, 12) ||
		attack.MatchesThrough(&other, 10, 12) || attack.MatchesThrough(nullptr, 10, 12)) { return 6; }
	const AttackIdentity inactive = AttackIdentity::From(&source, 0);
	if (inactive.Matches(&source, 0) || inactive.MatchesThrough(&source, 0, 2)) { return 7; }
	return 0;
}
