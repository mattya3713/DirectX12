#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Projectile/LegacySnowballMotion.h"

#include <cmath>
#include <limits>

int main()
{
	const DirectX::XMFLOAT3 spawn{ 0.0f, 2.0f, 0.0f };
	const DirectX::XMFLOAT3 target{ 6.0f, 2.0f, 12.0f };
	const auto initial{ LegacySnowballMotion::Flight(spawn, target, -1.0f) };
	const auto middle{ LegacySnowballMotion::Flight(spawn, target, LegacySnowballMotion::FlightSeconds * 0.5f) };
	const auto end{ LegacySnowballMotion::Flight(spawn, target, LegacySnowballMotion::FlightSeconds + 1.0f) };
	if (initial.x != spawn.x || initial.y != spawn.y || initial.z != spawn.z) { return 1; }
	if (end.x != target.x || end.y != target.y || end.z != target.z) { return 2; }
	if (std::fabs(middle.x - 3.0f) > 1e-5f || std::fabs(middle.z - 6.0f) > 1e-5f ||
		std::fabs(middle.y - (2.0f + 5.0f * LegacySnowballMotion::Space)) > 1e-5f) { return 3; }
	const auto returning{ LegacySnowballMotion::Return(target, spawn, LegacySnowballMotion::ReturnSeconds * 0.5f) };
	if (std::fabs(returning.x - 3.0f) > 1e-5f || std::fabs(returning.z - 6.0f) > 1e-5f) { return 4; }
	if (LegacySnowballMotion::Opacity(-1.0f) != 1.0f || LegacySnowballMotion::Opacity(LegacySnowballMotion::FadeSeconds) != 0.0f) { return 5; }
	if (!LegacySnowballMotion::IsFinite(spawn) || LegacySnowballMotion::IsFinite({ std::numeric_limits<float>::infinity(), 0.0f, 0.0f })) { return 6; }
	return 0;
}
