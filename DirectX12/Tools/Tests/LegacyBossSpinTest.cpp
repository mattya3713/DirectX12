#include <array>
#include <cassert>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossSpin.h"

int main()
{
	using Spin = LegacyBossSpin;
	constexpr float windup{ 0.5f };
	constexpr float active{ 2.0f };
	const auto windows{ Spin::Windows(windup, active) };
	assert(windows[0].Begin == windup);
	assert(windows[0].End < windows[1].Begin);
	assert(windows[1].End < windup + active);

	std::array<Spin::TimeSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> samples{};
	std::size_t count{};
	assert(Spin::BuildTimeSamples(0.0f, windup + active, windup, active, samples, count));
	assert(count >= 4);
	bool seen[2]{};
	float previous{};
	for (std::size_t index{}; index < count; ++index) {
		const auto& sample{ samples[index] };
		assert(sample.WindowIndex < 2);
		const auto& window{ windows[sample.WindowIndex] };
		assert(sample.Elapsed >= window.Begin && sample.Elapsed < window.End);
		assert(sample.FrameFraction >= 0.0f && sample.FrameFraction <= 1.0f);
		assert(sample.Elapsed >= previous);
		previous = sample.Elapsed;
		seen[sample.WindowIndex] = true;
	}
	assert(seen[0] && seen[1]);
	assert(Spin::BuildTimeSamples(windows[0].End, windows[1].Begin - 0.001f, windup, active, samples, count));
	assert(count == 0);
	std::array<Spin::TimeSample, 1> limited_samples{};
	assert(!Spin::BuildTimeSamples(0.0f, windup + active, windup, active, limited_samples, count));
	assert(count == 0);
	assert(!Spin::BuildTimeSamples(0.0f, std::numeric_limits<float>::quiet_NaN(), windup, active, samples, count));
	assert(count == 0);
}
