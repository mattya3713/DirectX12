#include <array>
#include <cassert>
#include <cmath>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossStomp.h"

int main()
{
	using Stomp = LegacyBossStomp;
	constexpr float windup{ 0.5f };
	constexpr float horizontal{ 1.0f };
	constexpr float clip{ 1.5f };
	const float landing{ windup + Stomp::GroundDuration(horizontal, clip) };
	Stomp::Window window{};
	assert(Stomp::TryWindow(windup, horizontal, clip, 0.0f, 0.0f, window));
	assert(window.Begin == landing && window.End == landing);
	assert(Stomp::Vertical(windup, windup, horizontal, clip, 4.0f) == 0.0f);
	assert(Stomp::Vertical(landing, windup, horizontal, clip, 4.0f) == 0.0f);
	assert(Stomp::Vertical(windup + 0.1f, windup, horizontal, clip, 4.0f) > 0.0f);

	std::array<Stomp::TimeSample, 1> samples{};
	std::size_t count{};
	assert(Stomp::BuildTimeSamples(windup, landing, windup, horizontal, clip, 0.0f, 0.0f, samples, count));
	assert(count == 1 && samples[0].Elapsed == landing && samples[0].FrameFraction == 1.0f);
	assert(Stomp::BuildTimeSamples(landing, landing + 0.1f, windup, horizontal, clip, 0.0f, 0.0f, samples, count));
	assert(count == 0);
	assert(Stomp::BuildTimeSamples(windup, landing + 0.1f, windup, horizontal, clip, 0.0f, 0.0f, samples, count));
	assert(count == 1 && samples[0].FrameFraction > 0.0f && samples[0].FrameFraction < 1.0f);
	assert(!Stomp::BuildTimeSamples(windup, landing, windup, horizontal, clip, 0.0f, 0.0f, {}, count));
	assert(count == 0);
	assert(!Stomp::BuildTimeSamples(windup, std::numeric_limits<float>::quiet_NaN(), windup, horizontal, clip, 0.0f, 0.0f, samples, count));
}
