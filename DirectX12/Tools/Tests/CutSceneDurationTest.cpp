#include "00_Game/80_CutScene/CutSceneData.h"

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

	event.Tracks.clear();
	event.RecalculateDuration();
	if (event.TotalDuration != 0.0f) { return 3; }
	return 0;
}