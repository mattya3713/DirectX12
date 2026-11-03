#include <cassert>
#include <cmath>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossJumpOnly.h"

int main()
{
	using Jump = LegacyBossJumpOnly;
	const float invalid{ std::numeric_limits<float>::quiet_NaN() };
	assert(Jump::Sample(invalid).Stage == Jump::Phase::Recovery);
	assert(Jump::Sample(0.0f).Stage == Jump::Phase::Windup);
	assert(Jump::Sample(Jump::Windup).Stage == Jump::Phase::Rise);
	assert(Jump::Sample(Jump::RiseEnd).Stage == Jump::Phase::Hidden);
	assert(!Jump::Sample(Jump::RiseEnd).Visible);
	assert(Jump::Sample(Jump::FallStart - 0.25f).Warning);
	assert(Jump::Sample(Jump::FallStart).Stage == Jump::Phase::Fall);
	assert(Jump::Sample(Jump::FallEnd).Stage == Jump::Phase::Recovery);
	assert(Jump::CrossesLanding(Jump::FallStart, Jump::FallEnd));
	assert(!Jump::CrossesLanding(Jump::FallEnd, Jump::FallEnd + 0.1f));
	assert(!Jump::CrossesLanding(Jump::FallStart, Jump::FallStart));
	assert(!Jump::CrossesLanding(invalid, Jump::FallEnd));

	const DirectX::XMFLOAT3 boss{ 10.0f, 5.0f, 0.0f };
	const DirectX::XMFLOAT3 target{ 0.0f, 2.0f, 0.0f };
	const auto landing{ Jump::Landing(boss, target, 1.0f) };
	assert(std::fabs(landing.x - 10.0f * Jump::Space) < 0.00001f);
	assert(landing.y == 1.0f && landing.z == 0.0f);
	const auto same{ Jump::Landing(target, target, 1.0f) };
	assert(same.x == target.x && same.y == 1.0f && same.z == target.z);
}
