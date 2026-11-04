#include "10_Ggraphic/20_Render/Particle/LegacyDodgeImpact.h"

#include <cstdint>

int main()
{
	LegacyDodgeImpact impact{};
	std::uint32_t random{ 123u };
	const DirectX::XMFLOAT3 start{};
	const DirectX::XMFLOAT3 target{ 0.0f, 0.0f, 2.0f };
	if (impact.IsActive() || impact.Start(start, start, 1.0f, random) || random != 123u) { return 1; }
	if (!impact.Start(start, target, 1.0f, random) || !impact.IsActive() || random == 123u) { return 2; }
	LegacyDodgeImpact copied{ impact };
	if (!copied.IsActive()) { return 3; }
	DirectX::XMFLOAT3 corners[4]{};
	DirectX::XMFLOAT4 color{};
	const DirectX::XMFLOAT3 right{ 1.0f, 0.0f, 0.0f };
	const DirectX::XMFLOAT3 up{ 0.0f, 1.0f, 0.0f };
	if (impact.WriteQuad(0, right, up, corners, color)) { return 4; }
	impact.Update(0.7f);
	if (!impact.WriteQuad(0, right, up, corners, color)) { return 5; }
	if (impact.WriteQuad(LegacyDodgeImpact::SPRITE_COUNT, right, up, corners, color)) { return 6; }
	if (impact.WriteQuad(0, right, right, corners, color)) { return 7; }
	impact.Update(1.0f);
	if (impact.IsActive()) { return 8; }
	copied.Clear();
	if (copied.IsActive()) { return 9; }
	return 0;
}
