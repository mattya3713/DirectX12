#include <array>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossSpin.h"

int main()
{
	using Spin = LegacyBossSpin;
	constexpr float windup{ 0.5f };
	constexpr float active{ 2.0f };
	const auto windows{ Spin::Windows(windup, active) };
	if (!(windows[0].Begin == windup)) { return 1; }
	if (!(windows[0].End < windows[1].Begin)) { return 2; }
	if (!(windows[1].End < windup + active)) { return 3; }

	std::array<Spin::TimeSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> samples{};
	std::size_t count{};
	if (!(Spin::BuildTimeSamples(0.0f, windup + active, windup, active, samples, count))) { return 4; }
	if (!(count >= 4)) { return 5; }
	bool seen[2]{};
	float previous{};
	for (std::size_t index{}; index < count; ++index) {
		const auto& sample{ samples[index] };
		if (!(sample.WindowIndex < 2)) { return 6; }
		const auto& window{ windows[sample.WindowIndex] };
		if (!(sample.Elapsed >= window.Begin && sample.Elapsed < window.End)) { return 7; }
		if (!(sample.FrameFraction >= 0.0f && sample.FrameFraction <= 1.0f)) { return 8; }
		if (!(sample.Elapsed >= previous)) { return 9; }
		previous = sample.Elapsed;
		seen[sample.WindowIndex] = true;
	}
	if (!(seen[0] && seen[1])) { return 10; }
	if (!(Spin::BuildTimeSamples(windows[0].End, windows[1].Begin - 0.001f, windup, active, samples, count))) { return 11; }
	if (!(count == 0)) { return 12; }
	std::array<Spin::TimeSample, 1> limited_samples{};
	if (!(!Spin::BuildTimeSamples(0.0f, windup + active, windup, active, limited_samples, count))) { return 13; }
	if (!(count == 0)) { return 14; }
	if (!(!Spin::BuildTimeSamples(0.0f, std::numeric_limits<float>::quiet_NaN(), windup, active, samples, count))) { return 15; }
	if (!(count == 0)) { return 16; }

	// active=10秒では両区間の要求点数が容量64を超え、削減されても成功する.
	constexpr float long_active{ 10.0f };
	const auto long_windows{ Spin::Windows(windup, long_active) };
	std::array<Spin::TimeSample, 64> reduced_samples{};
	if (!(Spin::BuildTimeSamples(0.0f, windup + long_active, windup, long_active, reduced_samples, count))) { return 17; }
	if (!(count == 64)) { return 18; }
	if (!(reduced_samples.front().WindowIndex == 0)) { return 19; }
	if (!(reduced_samples.back().WindowIndex == 1)) { return 20; }
	std::size_t window_counts[2]{};
	std::size_t window_ends[2]{};
	float previous_elapsed{};
	float previous_fraction{};
	for (std::size_t index{}; index < count; ++index) {
		const auto& sample{ reduced_samples[index] };
		if (!(sample.WindowIndex < 2)) { return 21; }
		if (!(index == 0 || sample.WindowIndex >= reduced_samples[index - 1].WindowIndex)) { return 22; }
		const auto& window{ long_windows[sample.WindowIndex] };
		if (!(sample.Elapsed >= window.Begin && sample.Elapsed < window.End)) { return 23; }
		if (!(sample.FrameFraction >= 0.0f && sample.FrameFraction <= 1.0f)) { return 24; }
		if (!(sample.Elapsed >= previous_elapsed)) { return 25; }
		if (!(sample.FrameFraction >= previous_fraction)) { return 26; }
		previous_elapsed = sample.Elapsed;
		previous_fraction = sample.FrameFraction;
		if (window_counts[sample.WindowIndex] == 0) {
			if (!(sample.Elapsed == window.Begin)) { return 27; }
		}
		window_ends[sample.WindowIndex] = index;
		++window_counts[sample.WindowIndex];
	}
	if (!(window_counts[0] >= 2 && window_counts[1] >= 2)) { return 28; }
	if (!(reduced_samples[window_ends[0]].Elapsed == std::nextafter(long_windows[0].End, long_windows[0].Begin))) { return 29; }
	if (!(reduced_samples[window_ends[1]].Elapsed == std::nextafter(long_windows[1].End, long_windows[1].Begin))) { return 30; }
	return 0;
}
