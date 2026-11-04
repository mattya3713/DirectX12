#include "10_Ggraphic/20_Render/Particle/LegacyDodgeWave.h"

#include <limits>
#include <vector>

int main()
{
	LegacyDodgeWave wave{};
	if (wave.IsActive() || wave.CountQuads() != 0) { return 1; }
	const DirectX::XMFLOAT3 start{ 0.0f, 0.0f, 0.0f };
	const DirectX::XMFLOAT3 target{ 0.0f, 0.0f, 2.0f };
	if (wave.Start(start, target, 0.0f) || wave.Start(start, start, 1.0f)) { return 2; }
	if (!wave.Start(start, target, 1.0f) || !wave.IsActive()) { return 3; }
	LegacyDodgeWave copied{ wave };
	if (!copied.IsActive() || copied.CountQuads() != wave.CountQuads()) { return 4; }
	const std::size_t count{ wave.CountQuads() * 4 };
	std::vector<DirectX::XMFLOAT3> positions(count);
	std::vector<DirectX::XMFLOAT2> uvs(count);
	std::vector<DirectX::XMFLOAT4> colors(count);
	if (wave.WriteQuads(positions, uvs, colors) != count) { return 5; }
	if (wave.WriteQuads(std::span<DirectX::XMFLOAT3>{}, uvs, colors) != 0) { return 6; }
	wave.Update(std::numeric_limits<float>::quiet_NaN());
	if (!wave.IsActive() || wave.CountQuads() * 4 != count) { return 7; }
	wave.Update(2.0f);
	if (wave.IsActive() || wave.CountQuads() != 0) { return 8; }
	return 0;
}
