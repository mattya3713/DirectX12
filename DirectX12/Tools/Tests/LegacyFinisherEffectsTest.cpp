#include <cmath>
#include <vector>

#include "10_Ggraphic/20_Render/Particle/LegacyFinisherEffects.h"

bool CheckGeometry(const LegacyFinisherEffects& Effects)
{
	const DirectX::XMFLOAT3 right{ 1.0f, 0.0f, 0.0f };
	const DirectX::XMFLOAT3 up{ 0.0f, 1.0f, 0.0f };
	for (const auto material : { LegacyFinisherEffects::Texture::Laser, LegacyFinisherEffects::Texture::Aurora,
		LegacyFinisherEffects::Texture::Particle }) {
		const std::size_t count = Effects.CountQuads(material) * 4;
		if (count > LegacyFinisherEffects::MAX_VERTICES) { return false; }
		std::vector<DirectX::XMFLOAT3> positions(count);
		std::vector<DirectX::XMFLOAT2> uvs(count);
		std::vector<DirectX::XMFLOAT4> colors(count);
		if (Effects.WriteQuads(material, positions, uvs, colors, right, up) != count) { return false; }
		for (const auto& position : positions) {
			if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) { return false; }
		}
		if (count > 0) {
			std::span<DirectX::XMFLOAT3> short_positions{ positions.data(), count - 1 };
			if (Effects.WriteQuads(material, short_positions, uvs, colors, right, up) != 0) { return false; }
		}
	}
	return true;
}

int main()
{
	LegacyFinisherEffects effects{};
	const DirectX::XMFLOAT3 position{ 0.0f, 0.0f, 0.0f };
	if (effects.IsStarted() || effects.IsActive()) { return 1; }
	if (effects.Start(position, 0.0f) || effects.IsStarted()) { return 2; }
	if (!effects.Start(position, 0.01f) || !CheckGeometry(effects)) { return 3; }
	const std::size_t startup_quads = effects.CountQuads(LegacyFinisherEffects::Texture::Aurora);
	effects.SetElapsed(1.0f);
	if (!effects.TriggerFinal(position, 1.0f)) { return 4; }
	effects.SetElapsed(1.1f);
	if (!CheckGeometry(effects) || !effects.TriggerFinish(position, 1.1f)) { return 5; }
	if (!effects.IsFinishTriggered() || !CheckGeometry(effects)) { return 6; }
	if (effects.TriggerFinish(position, 1.1f)) { return 7; }

	// 時間を戻そうとしても、表示中の形状は変わらない.
	const std::size_t before = effects.CountQuads(LegacyFinisherEffects::Texture::Particle);
	effects.SetElapsed(0.0f);
	if (effects.CountQuads(LegacyFinisherEffects::Texture::Particle) != before) { return 8; }

	// 発生から消滅まで、各素材の数と頂点出力を照合する.
	for (int step = 1; step <= 16; ++step) {
		effects.SetElapsed(1.1f + static_cast<float>(step) * 0.25f);
		if (!CheckGeometry(effects)) { return 9; }
	}
	if (effects.IsActive()) { return 10; }
	effects.Clear();
	if (effects.IsStarted() || effects.IsActive() || effects.IsFinishTriggered()) { return 11; }
	if (!effects.Start(position, 0.01f) || effects.IsFinishTriggered() ||
		effects.CountQuads(LegacyFinisherEffects::Texture::Aurora) != startup_quads || !CheckGeometry(effects)) { return 12; }
	if (!effects.TriggerFinal(position, 1.0f) || !effects.TriggerFinish(position, 1.1f)) { return 13; }
	return 0;
}
