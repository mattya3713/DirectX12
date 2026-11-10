#include <cmath>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossRootMotion.h"

int main()
{
	using Motion = LegacyBossRootMotion;
	const auto linear{ MyEasing::Type::Liner };
	const auto back{ MyEasing::Type::InOutBack };
	constexpr float start{ 1.0f };
	constexpr float duration{ 2.0f };
	constexpr float distance{ 10.0f };
	if (!(Motion::Delta(0.0f, 4.0f, start, duration, distance, linear) == distance)) { return 1; }
	if (!(Motion::Delta(0.0f, start, start, duration, distance, linear) == 0.0f)) { return 2; }
	if (!(Motion::Delta(3.0f, 4.0f, start, duration, distance, linear) == 0.0f)) { return 3; }
	if (!(Motion::Delta(0.0f, 4.0f, start, duration, distance, back) == distance)) { return 4; }
	if (!(Motion::Delta(4.0f, 0.0f, start, duration, distance, linear) == 0.0f)) { return 5; }
	if (!(Motion::Delta(0.0f, 4.0f, start, 0.0f, distance, linear) == 0.0f)) { return 6; }
	if (!(Motion::Delta(0.0f, std::numeric_limits<float>::quiet_NaN(), start, duration, distance, linear) == 0.0f)) { return 7; }

	for (const auto easing : { linear, back, MyEasing::Type::OutQuad, MyEasing::Type::InOutSine }) {
		float accumulated{};
		for (int step{ 0 }; step < 120; ++step) {
			const float begin{ static_cast<float>(step) / 30.0f };
			const float end{ static_cast<float>(step + 1) / 30.0f };
			accumulated += Motion::Delta(begin, end, start, duration, distance, easing);
		}
		if (!(std::fabs(accumulated - distance) < 0.0001f)) { return 8; }
	}
	return 0;
}
