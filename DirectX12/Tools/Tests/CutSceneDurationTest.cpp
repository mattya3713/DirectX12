#include "00_Game/80_CutScene/CutSceneData.h"

#include <limits>

int main()
{
	CutSceneEvent event{};
	CutSceneTrack track{};
	CutSceneKeyframe first{};
	CutSceneKeyframe last{};
	last.Time = 3.0f;
	track.Keyframes.push_back(first);
	track.Keyframes.push_back(last);
	event.Tracks.push_back(track);

	event.RecalculateDuration();
	if (event.TotalDuration != 3.0f) { return 1; }

	event.Tracks[0].Keyframes[1].Time = 5.0f;
	event.RecalculateDuration();
	if (event.TotalDuration != 5.0f) { return 2; }

	CutSceneKeyframe middle{};
	middle.Time = 2.0f;
	event.Tracks[0].Keyframes.push_back(middle);
	event.RecalculateDuration();
	if (event.TotalDuration != 5.0f) { return 4; }

	CutSceneKeyframe same{};
	same.Time = 2.0f;
	same.Scale = 2.0f;
	event.Tracks[0].Keyframes.push_back(same);
	if (!event.Tracks[0].SortKeyframes()) { return 5; }
	const auto& frames{ event.Tracks[0].Keyframes };
	if (frames[0].Time != 0.0f || frames[1].Time != 2.0f || frames[2].Scale != 2.0f || frames[3].Time != 5.0f) { return 6; }

	event.Tracks[0].Keyframes[0].Time = std::numeric_limits<float>::quiet_NaN();
	if (event.Tracks[0].SortKeyframes()) { return 7; }

	event.Tracks.clear();
	event.RecalculateDuration();
	if (event.TotalDuration != 0.0f) { return 3; }
	return 0;
}