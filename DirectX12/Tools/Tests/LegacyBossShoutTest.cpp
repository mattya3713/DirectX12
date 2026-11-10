#include <cmath>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossShout.h"

int main()
{
	const float invalid{ std::numeric_limits<float>::quiet_NaN() };
	if (!(!LegacyBossShout::Sample(invalid, 2.0f).Active)) { return 1; }
	if (!(!LegacyBossShout::Sample(0.0f, invalid).Active)) { return 2; }
	if (!(!LegacyBossShout::Sample(0.0f, 0.0f).Active)) { return 3; }
	if (!(!LegacyBossShout::Sample(-0.1f, 2.0f).Active)) { return 4; }
	if (!(!LegacyBossShout::Sample(2.0f, 2.0f).Active)) { return 5; }

	const float space{ 1.36f / 3.0f };
	const auto begin{ LegacyBossShout::Sample(0.0f, 2.0f) };
	const auto middle{ LegacyBossShout::Sample(0.5f, 2.0f) };
	const auto full{ LegacyBossShout::Sample(1.0f, 2.0f) };
	const auto later{ LegacyBossShout::Sample(1.5f, 2.0f) };
	if (!(begin.Active && middle.Active && full.Active && later.Active)) { return 6; }
	if (!(begin.Radius == 0.0f)) { return 7; }
	if (!(std::fabs(middle.Radius - 90.0f * space) < 0.0001f)) { return 8; }
	if (!(std::fabs(full.Radius - 180.0f * space) < 0.0001f)) { return 9; }
	if (!(later.Radius == full.Radius)) { return 10; }
	if (!(std::fabs(middle.CenterHeight - 1.5f * space) < 0.00001f)) { return 11; }
	return 0;
}
