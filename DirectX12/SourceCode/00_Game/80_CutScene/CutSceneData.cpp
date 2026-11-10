#include "stdafx.h"
#include "CutSceneData.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

	constexpr const char* kKeyName        = "Name";
	constexpr const char* kKeyDuration    = "TotalDuration";
	constexpr const char* kKeyTracks      = "Tracks";
	constexpr const char* kKeyType        = "Type";
	constexpr const char* kKeyTrackName   = "TrackName";
	constexpr const char* kKeyTargetMode  = "TargetMode";
	constexpr const char* kKeyTargetKey   = "TargetKey";
	constexpr const char* kKeyAnimClip    = "AnimClipName";
	constexpr const char* kKeyLoopAnim    = "IsLoopAnim";
	constexpr const char* kKeySound       = "SoundName";
	constexpr const char* kKeyLoopSound   = "IsLoopSound";
	constexpr const char* kKeyFrames      = "Keyframes";
	constexpr const char* kKeyTime        = "Time";
	constexpr const char* kKeyPosition    = "Position";
	constexpr const char* kKeyRotation    = "RotationDeg";
	constexpr const char* kKeyLookAt      = "LookAt";
	constexpr const char* kKeyScale       = "Scale";
	constexpr const char* kKeyEasing      = "Easing";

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
	for (const CutSceneKeyframe& frame : Keyframes) {
		if (!std::isfinite(frame.Time)) { return false; }
	}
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
				{ kKeyTime,     frame.Time },
				{ kKeyPosition, Vec3ToJson(frame.Position) },
				{ kKeyRotation, Vec3ToJson(frame.RotationDeg) },
				{ kKeyLookAt,   Vec3ToJson(frame.LookAt) },
				{ kKeyScale,    frame.Scale },
				{ kKeyEasing,   static_cast<int>(frame.Easing) },
			});
		}

		tracks.push_back({
			{ kKeyType,       static_cast<int>(track.Type) },
			{ kKeyTrackName,  track.Name },
			{ kKeyTargetMode, static_cast<int>(track.TargetMode) },
			{ kKeyTargetKey,  track.TargetKey },
			{ kKeyAnimClip,   track.AnimClipName },
			{ kKeyLoopAnim,   track.IsLoopAnim },
			{ kKeySound,      track.SoundName },
			{ kKeyLoopSound,  track.IsLoopSound },
			{ kKeyFrames,     std::move(frames) },
		});
	}

	return {
		{ kKeyName,     Event.Name },
		{ kKeyDuration, Event.TotalDuration },
		{ kKeyTracks,   std::move(tracks) },
	};
}

// JSONからカットシーンデータを作成.
bool CutSceneEventFromJson(const nlohmann::json& JsonData, CutSceneEvent& OutEvent)
{
	if (JsonData.is_null()) { return false; }

	CutSceneEvent event{};
	try {
		event.Name         = JsonData.value(kKeyName, "");
		event.TotalDuration = JsonData.value(kKeyDuration, 0.0f);

		const auto tracks_it{ JsonData.find(kKeyTracks) };
		if (tracks_it != JsonData.end() && tracks_it->is_array()) {
			for (const nlohmann::json& track_json : *tracks_it) {
				CutSceneTrack track{};
				track.Type       = TrackTypeFromInt(track_json.value(kKeyType, 0));
				track.Name       = track_json.value(kKeyTrackName, "");
				track.TargetMode = TargetModeFromInt(track_json.value(kKeyTargetMode, 0));
				track.TargetKey  = track_json.value(kKeyTargetKey, "");
				track.AnimClipName = track_json.value(kKeyAnimClip, "");
				track.IsLoopAnim = track_json.value(kKeyLoopAnim, false);
				track.SoundName  = track_json.value(kKeySound, "");
				track.IsLoopSound = track_json.value(kKeyLoopSound, false);

				const auto frames_it{ track_json.find(kKeyFrames) };
				if (frames_it != track_json.end() && frames_it->is_array()) {
					for (const nlohmann::json& frame_json : *frames_it) {
						CutSceneKeyframe frame{};
						frame.Time        = frame_json.value(kKeyTime, 0.0f);
						frame.Position    = Vec3FromJson(frame_json, kKeyPosition);
						frame.RotationDeg = Vec3FromJson(frame_json, kKeyRotation);
						frame.LookAt      = Vec3FromJson(frame_json, kKeyLookAt);
						frame.Scale       = frame_json.value(kKeyScale, 1.0f);
						frame.Easing      = static_cast<MyEasing::Type>(frame_json.value(kKeyEasing, 0));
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
