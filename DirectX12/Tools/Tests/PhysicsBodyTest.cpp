#include <cmath>

#include "00_Game/70_Physics/PhysicsBody.h"

int main()
{
	PhysicsBody body{};
	const auto initial = body.GetVelocity();
	if (initial.x != 0.0f || initial.y != 0.0f || initial.z != 0.0f) { return 1; }

	body.SetVelocity({ 6.0f, 8.0f, -4.0f });
	body.ApplyGravity(0.5f, 20.0f);
	body.ApplyDamping(0.5f, 1.5f);
	const float factor = std::exp(-0.75f);
	const auto velocity = body.GetVelocity();
	if (std::fabs(velocity.x - 6.0f * factor) > 0.00001f || velocity.y != -2.0f ||
		std::fabs(velocity.z + 4.0f * factor) > 0.00001f) { return 2; }

	const auto movement = body.Integrate(0.5f);
	if (std::fabs(movement.x - velocity.x * 0.5f) > 0.00001f || movement.y != -1.0f ||
		std::fabs(movement.z - velocity.z * 0.5f) > 0.00001f) { return 3; }
	if (body.GetVelocity().y != velocity.y) { return 4; }

	PhysicsBody split{};
	split.SetVelocity({ 6.0f, 8.0f, -4.0f });
	split.ApplyDamping(0.25f, 1.5f);
	split.ApplyDamping(0.25f, 1.5f);
	if (std::fabs(split.GetVelocity().x - velocity.x) > 0.00001f ||
		std::fabs(split.GetVelocity().z - velocity.z) > 0.00001f || split.GetVelocity().y != 8.0f) { return 5; }
	return 0;
}
