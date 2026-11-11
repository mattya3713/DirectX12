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

	// 複数トラックのうち、最も遅い終了時刻を採用する.
	CutSceneTrack later{};
	CutSceneKeyframe later_frame{};
	later_frame.Time = 7.0f;
	later.Keyframes.push_back(later_frame);
	event.Tracks.push_back(later);
	event.Tracks.emplace_back();
	event.RecalculateDuration();
	if (event.TotalDuration != 7.0f) { return 16; }
	event.Tracks.resize(1);

	CutSceneKeyframe same{};
	same.Time = 2.0f;
	same.Scale = 2.0f;
	event.Tracks[0].Keyframes.push_back(same);
	if (!event.Tracks[0].SortKeyframes()) { return 5; }
	const auto& frames{ event.Tracks[0].Keyframes };
	if (frames[0].Time != 0.0f || frames[1].Time != 2.0f || frames[2].Scale != 2.0f || frames[3].Time != 5.0f) { return 6; }
	if (!event.Tracks[0].SortKeyframes() || frames[1].Scale != 1.0f || frames[2].Scale != 2.0f) { return 17; }

	event.Tracks[0].Keyframes[0].Time = 4.0f;
	event.Tracks[0].Keyframes.back().Time = std::numeric_limits<float>::quiet_NaN();
	if (event.Tracks[0].SortKeyframes()) { return 7; }
	if (frames.front().Time != 4.0f || frames[1].Time != 2.0f) { return 18; }

	event.Tracks.clear();
	event.RecalculateDuration();
	if (event.TotalDuration != 0.0f) { return 3; }
	CutSceneEvent output{};
	output.Name = "original";
	output.TotalDuration = 8.0f;
	output.Tracks.push_back(track);
	try {
		const nlohmann::json malformed = { { "Name", "changed" }, { "Tracks", nlohmann::json::array({ { { "Type", "bad" } } }) } };
		if (CutSceneEventFromJson(malformed, output)) { return 8; }
	}
	catch (const nlohmann::json::exception&) { return 9; }
	if (output.Name != "original" || output.TotalDuration != 8.0f || output.Tracks.size() != 1) { return 10; }
	const nlohmann::json valid = CutSceneEventToJson(output);
	CutSceneEvent decoded{};
	if (!CutSceneEventFromJson(valid, decoded) || decoded.Name != output.Name || decoded.Tracks.size() != 1) { return 11; }
	if (CutSceneEventFromJson(nullptr, decoded) || decoded.Name != output.Name) { return 12; }
	if (CutSceneEventFromJson(nlohmann::json::array(), decoded) || decoded.Name != output.Name) { return 13; }
	const nlohmann::json invalid_vector = { { "Tracks", nlohmann::json::array({ { { "Keyframes", nlohmann::json::array({ { { "Position", { 1, "bad", 3 } } } }) } } }) } };
	if (CutSceneEventFromJson(invalid_vector, decoded) || decoded.Name != output.Name) { return 14; }
	if (!CutSceneEventFromJson(nlohmann::json::object(), decoded) || !decoded.Tracks.empty()) { return 15; }
	return 0;
}
