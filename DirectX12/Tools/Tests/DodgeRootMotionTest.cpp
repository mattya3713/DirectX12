#include <cassert>
#include <cmath>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/30_Dodge/DodgeRootMotion.h"

int main()
{
	assert(DodgeRootMotion::Sample(-1.0f) == 0.0f);
	assert(DodgeRootMotion::Sample(0.0f) == 0.0f);
	assert(DodgeRootMotion::Sample(0.25f) == 0.15625f);
	assert(DodgeRootMotion::Sample(0.5f) == 0.5f);
	assert(DodgeRootMotion::Sample(0.75f) == 0.84375f);
	assert(DodgeRootMotion::Sample(1.0f) == 1.0f);
	assert(DodgeRootMotion::Sample(2.0f) == 1.0f);

	float previous{ DodgeRootMotion::Sample(0.0f) };
	float distance{};
	for (int frame{ 1 }; frame <= 120; ++frame) {
		const float current{ DodgeRootMotion::Sample(static_cast<float>(frame) / 120.0f) };
		assert(current >= previous);
		distance += (current - previous) * DodgeRootMotion::Distance;
		previous = current;
	}
	assert(std::fabs(distance - DodgeRootMotion::Distance) < 0.0001f);
}
