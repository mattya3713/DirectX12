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

	// active=10秒では両区間の要求点数が容量64を超え、削減されても成功する.
	constexpr float long_active{ 10.0f };
	const auto long_windows{ Spin::Windows(windup, long_active) };
	std::array<Spin::TimeSample, 64> reduced_samples{};
	assert(Spin::BuildTimeSamples(0.0f, windup + long_active, windup, long_active, reduced_samples, count));
	assert(count == 64);
	assert(reduced_samples.front().WindowIndex == 0);
	assert(reduced_samples.back().WindowIndex == 1);
	std::size_t window_counts[2]{};
	std::size_t window_ends[2]{};
	float previous_elapsed{};
	float previous_fraction{};
	for (std::size_t index{}; index < count; ++index) {
		const auto& sample{ reduced_samples[index] };
		assert(sample.WindowIndex < 2);
		assert(index == 0 || sample.WindowIndex >= reduced_samples[index - 1].WindowIndex);
		const auto& window{ long_windows[sample.WindowIndex] };
		assert(sample.Elapsed >= window.Begin && sample.Elapsed < window.End);
		assert(sample.FrameFraction >= 0.0f && sample.FrameFraction <= 1.0f);
		assert(sample.Elapsed >= previous_elapsed);
		assert(sample.FrameFraction >= previous_fraction);
		previous_elapsed = sample.Elapsed;
		previous_fraction = sample.FrameFraction;
		if (window_counts[sample.WindowIndex] == 0) {
			assert(sample.Elapsed == window.Begin);
		}
		window_ends[sample.WindowIndex] = index;
		++window_counts[sample.WindowIndex];
	}
	assert(window_counts[0] >= 2 && window_counts[1] >= 2);
	assert(reduced_samples[window_ends[0]].Elapsed == std::nextafter(long_windows[0].End, long_windows[0].Begin));
	assert(reduced_samples[window_ends[1]].Elapsed == std::nextafter(long_windows[1].End, long_windows[1].Begin));
}
