#include <array>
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
	if (!(Stomp::TryWindow(windup, horizontal, clip, 0.0f, 0.0f, window))) { return 1; }
	if (!(window.Begin == landing && window.End == landing)) { return 2; }
	if (!(Stomp::Vertical(windup, windup, horizontal, clip, 4.0f) == 0.0f)) { return 3; }
	if (!(Stomp::Vertical(landing, windup, horizontal, clip, 4.0f) == 0.0f)) { return 4; }
	if (!(Stomp::Vertical(windup + 0.1f, windup, horizontal, clip, 4.0f) > 0.0f)) { return 5; }

	std::array<Stomp::TimeSample, 1> samples{};
	std::size_t count{};
	if (!(Stomp::BuildTimeSamples(windup, landing, windup, horizontal, clip, 0.0f, 0.0f, samples, count))) { return 6; }
	if (!(count == 1 && samples[0].Elapsed == landing && samples[0].FrameFraction == 1.0f)) { return 7; }
	if (!(Stomp::BuildTimeSamples(landing, landing + 0.1f, windup, horizontal, clip, 0.0f, 0.0f, samples, count))) { return 8; }
	if (!(count == 0)) { return 9; }
	if (!(Stomp::BuildTimeSamples(windup, landing + 0.1f, windup, horizontal, clip, 0.0f, 0.0f, samples, count))) { return 10; }
	if (!(count == 1 && samples[0].FrameFraction > 0.0f && samples[0].FrameFraction < 1.0f)) { return 11; }
	if (!(!Stomp::BuildTimeSamples(windup, landing, windup, horizontal, clip, 0.0f, 0.0f, {}, count))) { return 12; }
	if (!(count == 0)) { return 13; }
	if (!(!Stomp::BuildTimeSamples(windup, std::numeric_limits<float>::quiet_NaN(), windup, horizontal, clip, 0.0f, 0.0f, samples, count))) { return 14; }
	return 0;
}
