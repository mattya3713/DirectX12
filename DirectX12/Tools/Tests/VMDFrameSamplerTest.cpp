#include "10_Ggraphic/90_Legacy/PMX/VMD/VMDFrameSampler.h"

int main()
{
	std::vector<VMD::BoneFrame> frames(3);
	frames[0].FrameNo = 0;
	frames[1].FrameNo = 10;
	frames[2].FrameNo = 20;
	const auto matches = [&](float time, std::size_t before, std::size_t after) {
		const auto result = VMD::FindFrameInterval(frames, time);
		return result && result->first == before && result->second == after;
	};
	if (!matches(-1.0f, 0, 0) || !matches(0.0f, 0, 0) || !matches(0.5f, 0, 1) ||
		!matches(10.0f, 0, 1) || !matches(10.5f, 1, 2) || !matches(21.0f, 2, 2)) { return 1; }
	frames.clear();
	if (VMD::FindFrameInterval(frames, 0.0f)) { return 2; }
	frames.resize(1);
	if (!matches(0.5f, 0, 0)) { return 3; }
	return 0;
}
