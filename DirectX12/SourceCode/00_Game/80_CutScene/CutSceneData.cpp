#include "stdafx.h"
#include "CutSceneData.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

	constexpr const char* KEY_NAME        = "Name";
	constexpr const char* KEY_DURATION    = "TotalDuration";
	constexpr const char* KEY_TRACKS      = "Tracks";
	constexpr const char* KEY_TYPE        = "Type";
	constexpr const char* KEY_TRACK_NAME  = "TrackName";
	constexpr const char* KEY_TARGET_MODE = "TargetMode";
	constexpr const char* KEY_TARGET_KEY  = "TargetKey";
	constexpr const char* KEY_ANIM_CLIP   = "AnimClipName";
	constexpr const char* KEY_LOOP_ANIM   = "IsLoopAnim";
	constexpr const char* KEY_SOUND       = "SoundName";
	constexpr const char* KEY_LOOP_SOUND  = "IsLoopSound";
	constexpr const char* KEY_FRAMES      = "Keyframes";
	constexpr const char* KEY_TIME        = "Time";
	constexpr const char* KEY_POSITION    = "Position";
	constexpr const char* KEY_ROTATION    = "RotationDeg";
	constexpr const char* KEY_LOOK_AT     = "LookAt";
	constexpr const char* KEY_SCALE       = "Scale";
	constexpr const char* KEY_EASING      = "Easing";

	// 保存された値からトラックの種類を取得.
	eCutSceneTrackType TrackTypeFromInt(int Value) noexcept
	{
		if (Value == static_cast<int>(eCutSceneTrackType::SkinMesh)) { return eCutSceneTrackType::SkinMesh; }
		if (Value == static_cast<int>(eCutSceneTrackType::Sound)) { return eCutSceneTrackType::Sound; }
		return eCutSceneTrackType::Camera;
	}

	// 保存された値から操作対象の種類を取得.
	eCutSceneTargetMode TargetModeFromInt(int Value) noexcept
	{
		if (Value == static_cast<int>(eCutSceneTargetMode::ExistingInstance)) { return eCutSceneTargetMode::ExistingInstance; }
		return eCutSceneTargetMode::SpawnedInstance;
	}

	/**********************************************************
	* @brief     : JSONの配列から座標を取得.
	* @param[in] : JsonData 読み取り元.
	* @param[in] : Key      座標のキー.
	* @return    : DirectX::XMFLOAT3 座標. 配列がなければ原点.
	**********************************************************/
	DirectX::XMFLOAT3 Vec3FromJson(const nlohmann::json& JsonData, const char* Key)
	{
		DirectX::XMFLOAT3 result{ 0.0f, 0.0f, 0.0f };
		const auto it{ JsonData.find(Key) };
		if (it != JsonData.end() && it->is_array() && it->size() >= 3) {
			result.x = (*it)[0].get<float>();
			result.y = (*it)[1].get<float>();
			result.z = (*it)[2].get<float>();
		}
		return result;
	}

	// 座標をJSONの配列へ変換.
	nlohmann::json Vec3ToJson(const DirectX::XMFLOAT3& Value)
	{
		return nlohmann::json::array({ Value.x, Value.y, Value.z });
	}

}

// キーフレームを時刻順に並べる.
bool CutSceneTrack::SortKeyframes()
{
	if (Keyframes.empty()) { return true; }

	// 順序を調べながら全時刻を検証し、すでに整列済みならそのまま使う.
	bool is_sorted{ true };
	float previous_time{ Keyframes.front().Time };
	for (const CutSceneKeyframe& frame : Keyframes) {
		if (!std::isfinite(frame.Time)) { return false; }
		if (frame.Time < previous_time) { is_sorted = false; }
		previous_time = frame.Time;
	}
	if (is_sorted) { return true; }

	std::stable_sort(Keyframes.begin(), Keyframes.end(),
		[](const CutSceneKeyframe& Left, const CutSceneKeyframe& Right) { return Left.Time < Right.Time; });
	return true;
}

// 最後のキーフレームの時刻を取得.
float CutSceneTrack::EndTime() const noexcept
{
	if (Keyframes.empty()) { return 0.0f; }
	float end_time{ Keyframes.front().Time };
	for (const CutSceneKeyframe& frame : Keyframes) {
		if (frame.Time > end_time) { end_time = frame.Time; }
	}
	return end_time;
}

// トラックから再生時間を更新.
void CutSceneEvent::RecalculateDuration() noexcept
{
	TotalDuration = 0.0f;
	for (const CutSceneTrack& track : Tracks) {
		const float end_time{ track.EndTime() };
		if (end_time > TotalDuration) { TotalDuration = end_time; }
	}
}

// カットシーンデータをJSONへ変換.
nlohmann::json CutSceneEventToJson(const CutSceneEvent& Event)
{
	nlohmann::json tracks = nlohmann::json::array();

	for (const CutSceneTrack& track : Event.Tracks) {
		nlohmann::json frames = nlohmann::json::array();
		for (const CutSceneKeyframe& frame : track.Keyframes) {
			frames.push_back({
				{ KEY_TIME,     frame.Time },
				{ KEY_POSITION, Vec3ToJson(frame.Position) },
				{ KEY_ROTATION, Vec3ToJson(frame.RotationDeg) },
				{ KEY_LOOK_AT,   Vec3ToJson(frame.LookAt) },
				{ KEY_SCALE,    frame.Scale },
				{ KEY_EASING,   static_cast<int>(frame.Easing) },
			});
		}

		tracks.push_back({
			{ KEY_TYPE,       static_cast<int>(track.Type) },
			{ KEY_TRACK_NAME,  track.Name },
			{ KEY_TARGET_MODE, static_cast<int>(track.TargetMode) },
			{ KEY_TARGET_KEY,  track.TargetKey },
			{ KEY_ANIM_CLIP,   track.AnimClipName },
			{ KEY_LOOP_ANIM,   track.IsLoopAnim },
			{ KEY_SOUND,      track.SoundName },
			{ KEY_LOOP_SOUND,  track.IsLoopSound },
			{ KEY_FRAMES,     std::move(frames) },
		});
	}

	return {
		{ KEY_NAME,     Event.Name },
		{ KEY_DURATION, Event.TotalDuration },
		{ KEY_TRACKS,   std::move(tracks) },
	};
}

// JSONからカットシーンデータを作成.
bool CutSceneEventFromJson(const nlohmann::json& JsonData, CutSceneEvent& OutEvent)
{
	if (JsonData.is_null()) { return false; }

	CutSceneEvent event{};
	try {
		event.Name         = JsonData.value(KEY_NAME, "");
		event.TotalDuration = JsonData.value(KEY_DURATION, 0.0f);

		const auto tracks_it{ JsonData.find(KEY_TRACKS) };
		if (tracks_it != JsonData.end() && tracks_it->is_array()) {
			event.Tracks.reserve(tracks_it->size());
			for (const nlohmann::json& track_json : *tracks_it) {
				CutSceneTrack track{};
				track.Type       = TrackTypeFromInt(track_json.value(KEY_TYPE, 0));
				track.Name       = track_json.value(KEY_TRACK_NAME, "");
				track.TargetMode = TargetModeFromInt(track_json.value(KEY_TARGET_MODE, 0));
				track.TargetKey  = track_json.value(KEY_TARGET_KEY, "");
				track.AnimClipName = track_json.value(KEY_ANIM_CLIP, "");
				track.IsLoopAnim = track_json.value(KEY_LOOP_ANIM, false);
				track.SoundName  = track_json.value(KEY_SOUND, "");
				track.IsLoopSound = track_json.value(KEY_LOOP_SOUND, false);

				const auto frames_it{ track_json.find(KEY_FRAMES) };
				if (frames_it != track_json.end() && frames_it->is_array()) {
					track.Keyframes.reserve(frames_it->size());
					for (const nlohmann::json& frame_json : *frames_it) {
						CutSceneKeyframe frame{};
						frame.Time        = frame_json.value(KEY_TIME, 0.0f);
						frame.Position    = Vec3FromJson(frame_json, KEY_POSITION);
						frame.RotationDeg = Vec3FromJson(frame_json, KEY_ROTATION);
						frame.LookAt      = Vec3FromJson(frame_json, KEY_LOOK_AT);
						frame.Scale       = frame_json.value(KEY_SCALE, 1.0f);
						frame.Easing      = static_cast<MyEasing::Type>(frame_json.value(KEY_EASING, 0));
						track.Keyframes.push_back(frame);
					}
				}

				event.Tracks.push_back(std::move(track));
			}
		}

	}
	catch (const nlohmann::json::exception&) {
		return false;
	}
	OutEvent = std::move(event);
	return true;
}
