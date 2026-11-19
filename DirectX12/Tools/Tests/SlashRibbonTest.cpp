#include <cmath>
#include <limits>
#include <type_traits>

#include "10_Ggraphic/20_Render/Particle/SlashRibbon.h"

static_assert(std::is_copy_assignable_v<SlashRibbon>);

int main()
{
	const DirectX::XMFLOAT3 origin{ 0.0f, 0.0f, 0.0f };
	const DirectX::XMFLOAT3 normal{ 0.0f, 1.0f, 0.0f };
	const DirectX::XMFLOAT3 target{ 0.0f, 0.0f, 4.0f };
	const DirectX::XMFLOAT4 color{ 1.0f, 0.5f, 0.2f, 1.0f };
	SlashRibbon ribbon{};
	if (ribbon.IsActive()) { return 1; }
	if (!ribbon.Start(origin, normal, 0.0f, 2.0f, 0.4f, color, 1.0f)) { return 2; }
	for (int index = 0; index < SlashRibbon::RIBBON_SEGMENT_COUNT; ++index) {
		DirectX::XMFLOAT3 positions[4]{};
		DirectX::XMFLOAT4 colors[4]{};
		if (!ribbon.WriteSegment(index, positions, colors)) { return 3; }
		for (const auto& position : positions) {
			if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) { return 4; }
		}
	}
	DirectX::XMFLOAT3 before[4]{};
	DirectX::XMFLOAT4 before_colors[4]{};
	if (!ribbon.StartMoving(origin, target, 2.0f, 0.4f, color, 1.0f)) { return 5; }
	if (!ribbon.WriteSegment(3, before, before_colors)) { return 6; }
	ribbon.Update(0.5f);
	DirectX::XMFLOAT3 after[4]{};
	DirectX::XMFLOAT4 after_colors[4]{};
	if (!ribbon.WriteSegment(3, after, after_colors)) { return 7; }
	if (std::fabs(after[0].z - before[0].z - 2.0f) > 0.0001f) { return 8; }
	ribbon.Update(0.5f);
	if (ribbon.IsActive() || ribbon.WriteSegment(3, after, after_colors)) { return 9; }
	const float nan = (std::numeric_limits<float>::quiet_NaN)();
	if (ribbon.Start(origin, normal, nan, 2.0f, 0.4f, color, 1.0f) || ribbon.IsActive()) { return 10; }
	if (ribbon.StartMoving(origin, origin, 2.0f, 0.4f, color, 1.0f)) { return 11; }
	ribbon = SlashRibbon{};
	if (ribbon.IsActive()) { return 12; }
	return 0;
}
