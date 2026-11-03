#include <cassert>
#include <cmath>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossShout.h"

int main()
{
	const float invalid{ std::numeric_limits<float>::quiet_NaN() };
	assert(!LegacyBossShout::Sample(invalid, 2.0f).Active);
	assert(!LegacyBossShout::Sample(0.0f, invalid).Active);
	assert(!LegacyBossShout::Sample(0.0f, 0.0f).Active);
	assert(!LegacyBossShout::Sample(-0.1f, 2.0f).Active);
	assert(!LegacyBossShout::Sample(2.0f, 2.0f).Active);

	const float space{ 1.36f / 3.0f };
	const auto begin{ LegacyBossShout::Sample(0.0f, 2.0f) };
	const auto middle{ LegacyBossShout::Sample(0.5f, 2.0f) };
	const auto full{ LegacyBossShout::Sample(1.0f, 2.0f) };
	const auto later{ LegacyBossShout::Sample(1.5f, 2.0f) };
	assert(begin.Active && middle.Active && full.Active && later.Active);
	assert(begin.Radius == 0.0f);
	assert(std::fabs(middle.Radius - 90.0f * space) < 0.0001f);
	assert(std::fabs(full.Radius - 180.0f * space) < 0.0001f);
	assert(later.Radius == full.Radius);
	assert(std::fabs(middle.CenterHeight - 1.5f * space) < 0.00001f);
}
