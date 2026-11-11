#include "stdafx.h"
#include "CutScenePlayer.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <utility>

#include "00_Game/10_Object/00_Base/GameObject.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/30_Camera/50_Keyframe/KeyframeCamera.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "99_Utility/FileManager/FileManager.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/Math/Easing/Easing.h"
#include "99_Utility/Sound/SoundManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	constexpr float DEG_TO_RAD{ DirectX::XM_PI / 180.0f };
}

// 初期化.
CutScenePlayer::CutScenePlayer()
	: m_Tracks                {}
	, m_TrackStarted          {}
	, m_EventName             {}
	, m_TotalDuration         { 0.0f }
	, m_ElapsedTime           { 0.0f }
	, m_CameraFovDegrees      { 35.0f }
	, m_IsPlaying             { false }
	, m_OnFinished            {}
	, m_ActiveLoopSoundNames  {}
	, m_TargetResolveWarned   { false }
{
}

// 名前を指定してカットシーンを再生.
bool CutScenePlayer::Play(const std::string& CutSceneName, std::function<void()> OnFinished)
{
	const nlohmann::json data = FileManager::JsonLoad(std::filesystem::path{ "Data/Json/CutScene/" } / (CutSceneName + ".json"));
	CutSceneEvent event{};
	if (!CutSceneEventFromJson(data, event)) {
		return false;
	}
	event.RecalculateDuration();
	return PlayEvent(event, std::move(OnFinished));
}

// カットシーンデータを直接再生.
bool CutScenePlayer::PlayEvent(const CutSceneEvent& Event, std::function<void()> OnFinished, float CameraFovDegrees)
{
	if (Event.Tracks.empty() || !std::isfinite(Event.TotalDuration) ||
		!std::isfinite(CameraFovDegrees) || CameraFovDegrees <= 0.0f || CameraFovDegrees >= 180.0f) { return false; }

	// 再生用のコピーを時刻順にする.
	std::vector<CutSceneTrack> tracks{ Event.Tracks };
	for (CutSceneTrack& track : tracks) {
		if (!track.SortKeyframes()) { return false; }
	}
	// 領域の確保が終わってから再生状態を切り替える.
	std::vector<bool> track_started(tracks.size(), false);
	std::string event_name{ Event.Name };

	m_Tracks        = std::move(tracks);
	m_TrackStarted  = std::move(track_started);
	m_EventName     = std::move(event_name);
	m_TotalDuration = Event.TotalDuration;
	m_ElapsedTime   = 0.0f;
	m_CameraFovDegrees = CameraFovDegrees;
	m_IsPlaying     = true;
	m_OnFinished    = std::move(OnFinished);
	m_TargetResolveWarned = false; // 新しい再生ごとに警告を出し直せるようにする.

	return true;
}

// 再生を中断.
void CutScenePlayer::Stop()
{
	m_IsPlaying   = false;
	m_OnFinished  = nullptr;

	// 再生したSE名を指定してループを停止する(同名のループにも作用する).
	if (SoundManager* p_sound_manager = ServiceLocator::Get<SoundManager>()) {
		for (const std::string& sound_name : m_ActiveLoopSoundNames) {
			p_sound_manager->StopLooping(sound_name);
		}
	}
	m_ActiveLoopSoundNames.clear();
}

// 再生時間とトラックを更新.
void CutScenePlayer::Update(float DeltaTime)
{
	if (!m_IsPlaying) { return; }

	m_ElapsedTime += DeltaTime;

	for (size_t i{ 0 }; i < m_Tracks.size(); ++i) {
		const CutSceneTrack& track{ m_Tracks[i] };

		if (track.Keyframes.empty()) { continue; }

		const float start_time{ track.Keyframes.front().Time };
		if (m_ElapsedTime < start_time) { continue; }

		if (!m_TrackStarted[i]) {
			m_TrackStarted[i] = true;
			BeginTrack(track);
		}

		if (track.Type == eCutSceneTrackType::SkinMesh) {
			// キーフレームのTimeはタイムライン上の絶対時刻なので、経過時間をそのまま渡す.
			ProcessSkinMeshTrack(track, m_ElapsedTime);
		}
	}

	// 全トラック終了(=イベント時間経過)で停止しコールバック.
	if (m_ElapsedTime >= m_TotalDuration) {
		std::function<void()> finished{ std::move(m_OnFinished) };
		Stop();
		if (finished) { finished(); }
	}
}

// トラックを開始.
void CutScenePlayer::BeginTrack(const CutSceneTrack& Track)
{
	switch (Track.Type) {
	case eCutSceneTrackType::Camera:
	{
		CameraManager* p_camera_manager{ ServiceLocator::Get<CameraManager>() };
		if (!p_camera_manager) { break; }

		// キーフレームをKeyframeCameraへ変換し、OneShotとして再生する
		// (ParryReaction演出カメラと同じ仕組み. 再生後に自動で元カメラへ戻る).
		std::vector<CameraKeyframe> frames{};
		frames.reserve(Track.Keyframes.size());
		const float fov_radians{ DirectX::XMConvertToRadians(m_CameraFovDegrees) };
		float previous_time{ 0.0f };
		for (const CutSceneKeyframe& frame : Track.Keyframes) {
			// CameraKeyframeのDurationは区間ごとの遷移時間. 先頭は未使用なので0を入れる.
			const float duration{ frames.empty() ? 0.0f : frame.Time - previous_time };
			frames.push_back({ frame.Position, frame.LookAt, fov_radians, duration, frame.Easing });
			previous_time = frame.Time;
		}

		p_camera_manager->PlayOneShot("CutScene_" + m_EventName, std::move(frames));
		break;
	}

	case eCutSceneTrackType::SkinMesh:
	{
		// 対象のアニメーションを切り替える.
		if (Track.AnimClipName.empty() || Track.TargetMode != eCutSceneTargetMode::ExistingInstance) { break; }

		if (Track.TargetKey == "Player") {
			if (Player* p_player = ServiceLocator::Get<Player>()) { p_player->PlayNamedClip(Track.AnimClipName); }
		}
		else if (Track.TargetKey == "Boss") {
			if (Boss* p_boss = ServiceLocator::Get<Boss>()) { p_boss->PlayNamedClip(Track.AnimClipName); }
		}
		break;
	}

	case eCutSceneTrackType::Sound:
	{
		if (Track.SoundName.empty()) { break; }
		if (SoundManager* p_sound_manager = ServiceLocator::Get<SoundManager>()) {
			p_sound_manager->Play(Track.SoundName, Track.IsLoopSound);
			if (Track.IsLoopSound) { m_ActiveLoopSoundNames.push_back(Track.SoundName); }
		}
		break;
	}

	default:
		break;
	}
}

// 対象の姿勢を更新.
void CutScenePlayer::ProcessSkinMeshTrack(const CutSceneTrack& Track, float Elapsed)
{
	// 実インスタンスの解決(v1はExistingInstanceのみ. SpawnedInstanceは要MmdlRenderer登録で別タスク).
	GameObject* p_target{ nullptr };
	if (Track.TargetMode == eCutSceneTargetMode::ExistingInstance) {
		if (Track.TargetKey == "Player") {
			p_target = ServiceLocator::Get<Player>();
		}
		else if (Track.TargetKey == "Boss") {
			p_target = ServiceLocator::Get<Boss>();
		}
	}

	if (p_target == nullptr) {
		// 対象が見つからない場合は再生ごとに1回だけ警告する.
		if (!m_TargetResolveWarned) {
			m_TargetResolveWarned = true;
			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogWarning("CutScenePlayer: SkinMeshトラックのターゲットを解決できません: " + Track.TargetKey);
			}
		}
		return;
	}

	// 現在時刻を挟むキーフレーム対を見つけて補間する.
	const size_t frame_count{ Track.Keyframes.size() };
	if (frame_count == 0) { return; }

	const CutSceneKeyframe* cp_prev{ &Track.Keyframes.front() };
	const CutSceneKeyframe* cp_next{ &Track.Keyframes.back() };

	for (size_t i{ 0 }; i + 1 < frame_count; ++i) {
		if (Elapsed >= Track.Keyframes[i].Time && Elapsed < Track.Keyframes[i + 1].Time) {
			cp_prev = &Track.Keyframes[i];
			cp_next = &Track.Keyframes[i + 1];
			break;
		}
	}

	const float segment = (cp_next->Time > cp_prev->Time) ? (cp_next->Time - cp_prev->Time) : 1.0f;
	const float local   = std::clamp(Elapsed - cp_prev->Time, 0.0f, segment);

	DirectX::XMFLOAT3 position{};
	DirectX::XMFLOAT3 rotation{};
	float scale{ 1.0f };

	MyEasing::UpdateEasing(cp_next->Easing, local, segment, cp_prev->Position.x, cp_next->Position.x, position.x);
	MyEasing::UpdateEasing(cp_next->Easing, local, segment, cp_prev->Position.y, cp_next->Position.y, position.y);
	MyEasing::UpdateEasing(cp_next->Easing, local, segment, cp_prev->Position.z, cp_next->Position.z, position.z);
	MyEasing::UpdateEasing(cp_next->Easing, local, segment, cp_prev->RotationDeg.x * DEG_TO_RAD, cp_next->RotationDeg.x * DEG_TO_RAD, rotation.x);
	MyEasing::UpdateEasing(cp_next->Easing, local, segment, cp_prev->RotationDeg.y * DEG_TO_RAD, cp_next->RotationDeg.y * DEG_TO_RAD, rotation.y);
	MyEasing::UpdateEasing(cp_next->Easing, local, segment, cp_prev->RotationDeg.z * DEG_TO_RAD, cp_next->RotationDeg.z * DEG_TO_RAD, rotation.z);
	MyEasing::UpdateEasing(cp_next->Easing, local, segment, cp_prev->Scale, cp_next->Scale, scale);

	Transform transform{};
	transform.Position = position;
	transform.Rotation = rotation;
	transform.Scale    = { scale, scale, scale };
	p_target->SetTransform(transform);
}
