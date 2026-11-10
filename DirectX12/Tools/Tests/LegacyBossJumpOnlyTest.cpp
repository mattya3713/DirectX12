#include <cmath>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossJumpOnly.h"

int main()
{
	using Jump = LegacyBossJumpOnly;
	const float invalid{ std::numeric_limits<float>::quiet_NaN() };
	if (!(Jump::Sample(invalid).Stage == Jump::Phase::Recovery)) { return 1; }
	if (!(Jump::Sample(0.0f).Stage == Jump::Phase::Windup)) { return 2; }
	if (!(Jump::Sample(Jump::Windup).Stage == Jump::Phase::Rise)) { return 3; }
	if (!(Jump::Sample(Jump::RiseEnd).Stage == Jump::Phase::Hidden)) { return 4; }
	if (!(!Jump::Sample(Jump::RiseEnd).Visible)) { return 5; }
	if (!(Jump::Sample(Jump::FallStart - 0.25f).Warning)) { return 6; }
	if (!(Jump::Sample(Jump::FallStart).Stage == Jump::Phase::Fall)) { return 7; }
	if (!(Jump::Sample(Jump::FallEnd).Stage == Jump::Phase::Recovery)) { return 8; }
	if (!(Jump::CrossesLanding(Jump::FallStart, Jump::FallEnd))) { return 9; }
	if (!(!Jump::CrossesLanding(Jump::FallEnd, Jump::FallEnd + 0.1f))) { return 10; }
	if (!(!Jump::CrossesLanding(Jump::FallStart, Jump::FallStart))) { return 11; }
	if (!(!Jump::CrossesLanding(invalid, Jump::FallEnd))) { return 12; }

	const DirectX::XMFLOAT3 boss{ 10.0f, 5.0f, 0.0f };
	const DirectX::XMFLOAT3 target{ 0.0f, 2.0f, 0.0f };
	const auto landing{ Jump::Landing(boss, target, 1.0f) };
	if (!(std::fabs(landing.x - 10.0f * Jump::Space) < 0.00001f)) { return 13; }
	if (!(landing.y == 1.0f && landing.z == 0.0f)) { return 14; }
	const auto same{ Jump::Landing(target, target, 1.0f) };
	if (!(same.x == target.x && same.y == 1.0f && same.z == target.z)) { return 15; }
	return 0;
}
