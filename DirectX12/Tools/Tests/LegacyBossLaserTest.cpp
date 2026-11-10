#include <cmath>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossLaser.h"

int main()
{
	const float invalid{ std::numeric_limits<float>::quiet_NaN() };
	if (!(!LegacyBossLaser::Sample(invalid, 1.0f).Active)) { return 1; }
	if (!(!LegacyBossLaser::Sample(0.5f, invalid).Active)) { return 2; }
	if (!(!LegacyBossLaser::Sample(0.0f, 0.0f, true).Active)) { return 3; }
	if (!(!LegacyBossLaser::Sample(-0.1f, 1.0f, true).Active)) { return 4; }
	if (!(!LegacyBossLaser::Sample(1.1f, 1.0f, true).Active)) { return 5; }
	if (!(!LegacyBossLaser::Sample(0.0f, 1.0f).Active)) { return 6; }
	if (!(!LegacyBossLaser::Sample(1.0f, 1.0f).Active)) { return 7; }

	const float space{ 1.36f / 3.0f };
	const auto begin{ LegacyBossLaser::Sample(0.0f, 1.0f, true) };
	const auto middle{ LegacyBossLaser::Sample(0.5f, 1.0f) };
	const auto end{ LegacyBossLaser::Sample(1.0f, 1.0f, true) };
	if (!(begin.Active && middle.Active && end.Active)) { return 8; }
	if (!(begin.Radius == 0.0f)) { return 9; }
	if (!(std::fabs(middle.Radius - 2.5f * space) < 0.00001f)) { return 10; }
	if (!(std::fabs(end.Radius - 5.0f * space) < 0.00001f)) { return 11; }
	if (!(std::fabs(middle.Height - 40.0f * space) < 0.00001f)) { return 12; }
	if (!(std::fabs(begin.ForwardOffset + 35.0f * space) < 0.00001f)) { return 13; }
	if (!(std::fabs(end.ForwardOffset - 115.0f * space) < 0.00001f)) { return 14; }
	return 0;
}
