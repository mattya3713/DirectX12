#include <cassert>
#include <cmath>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossLaser.h"

int main()
{
	const float invalid{ std::numeric_limits<float>::quiet_NaN() };
	assert(!LegacyBossLaser::Sample(invalid, 1.0f).Active);
	assert(!LegacyBossLaser::Sample(0.5f, invalid).Active);
	assert(!LegacyBossLaser::Sample(0.0f, 0.0f, true).Active);
	assert(!LegacyBossLaser::Sample(-0.1f, 1.0f, true).Active);
	assert(!LegacyBossLaser::Sample(1.1f, 1.0f, true).Active);
	assert(!LegacyBossLaser::Sample(0.0f, 1.0f).Active);
	assert(!LegacyBossLaser::Sample(1.0f, 1.0f).Active);

	const float space{ 1.36f / 3.0f };
	const auto begin{ LegacyBossLaser::Sample(0.0f, 1.0f, true) };
	const auto middle{ LegacyBossLaser::Sample(0.5f, 1.0f) };
	const auto end{ LegacyBossLaser::Sample(1.0f, 1.0f, true) };
	assert(begin.Active && middle.Active && end.Active);
	assert(begin.Radius == 0.0f);
	assert(std::fabs(middle.Radius - 2.5f * space) < 0.00001f);
	assert(std::fabs(end.Radius - 5.0f * space) < 0.00001f);
	assert(std::fabs(middle.Height - 40.0f * space) < 0.00001f);
	assert(std::fabs(begin.ForwardOffset + 35.0f * space) < 0.00001f);
	assert(std::fabs(end.ForwardOffset - 115.0f * space) < 0.00001f);
}
