#include <cmath>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/30_Dodge/DodgeRootMotion.h"

int main()
{
	if (DodgeRootMotion::Sample(-1.0f) != 0.0f) {
		return 1;
	}
	if (DodgeRootMotion::Sample(0.0f) != 0.0f) {
		return 2;
	}
	if (DodgeRootMotion::Sample(0.25f) != 0.15625f) {
		return 3;
	}
	if (DodgeRootMotion::Sample(0.5f) != 0.5f) {
		return 4;
	}
	if (DodgeRootMotion::Sample(0.75f) != 0.84375f) {
		return 5;
	}
	if (DodgeRootMotion::Sample(1.0f) != 1.0f) {
		return 6;
	}
	if (DodgeRootMotion::Sample(2.0f) != 1.0f) {
		return 7;
	}

	float previous{ DodgeRootMotion::Sample(0.0f) };
	float distance{};
	for (int frame{ 1 }; frame <= 120; ++frame) {
		const float current{ DodgeRootMotion::Sample(static_cast<float>(frame) / 120.0f) };
		if (!(current >= previous)) {
			return 8;
		}
		distance += (current - previous) * DodgeRootMotion::Distance;
		previous = current;
	}
	if (!(std::fabs(distance - DodgeRootMotion::Distance) < 0.0001f)) {
		return 9;
	}
	return 0;
}
