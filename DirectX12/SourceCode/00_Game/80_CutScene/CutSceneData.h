#pragma once

#include <DirectXMath.h>
#include <string>
#include <vector>

#include "json/json.hpp"
#include "99_Utility/Math/Easing/Easing.h"

enum class eCutSceneTrackType
{
	Camera = 0,
	SkinMesh,
	Sound,
};

enum class eCutSceneTargetMode
{
	SpawnedInstance = 0,   // 専用の一時インスタンスを生成して操作する(v1は未対応. 警告を出してスキップ).
	ExistingInstance = 1,  // TargetKey("Player"/"Boss")でServiceLocatorから実インスタンスを解決する.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : カットシーンのキーフレーム.
**********************************************************************************/
struct CutSceneKeyframe
{
	float Time = 0.0f;

	DirectX::XMFLOAT3 Position   = { 0.0f, 0.0f, 0.0f };
	DirectX::XMFLOAT3 RotationDeg = { 0.0f, 0.0f, 0.0f }; // オイラー角(度).
	DirectX::XMFLOAT3 LookAt     = { 0.0f, 0.0f, 0.0f }; // Cameraトラック用注視点.
	float Scale = 1.0f;

	MyEasing::Type Easing = MyEasing::Type::Liner;
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : カットシーンのトラック.
**********************************************************************************/
struct CutSceneTrack
{
	eCutSceneTrackType Type = eCutSceneTrackType::Camera;
	std::string Name;

	eCutSceneTargetMode TargetMode = eCutSceneTargetMode::ExistingInstance;
	std::string TargetKey;      // ExistingInstance用の解決キー("Player"/"Boss").

	std::string AnimClipName;   // SkinMesh用(空ならアニメ変更なし).
	bool IsLoopAnim = false;    // SkinMesh用(未使用情報. 将来拡張).

	std::string SoundName;      // Sound用(SE名).
	bool IsLoopSound = false;

	std::vector<CutSceneKeyframe> Keyframes;

	// キーフレームを時刻順に並べる. 非有限の時刻があればfalse.
	bool SortKeyframes();

	// 最も遅いキーフレームの時刻(キーフレームが無ければ0).
	float EndTime() const noexcept;
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : カットシーンの再生データ.
**********************************************************************************/
struct CutSceneEvent
{
	std::string Name;
	float TotalDuration = 0.0f;
	std::vector<CutSceneTrack> Tracks;

	// TracksからTotalDurationを再計算する.
	void RecalculateDuration() noexcept;
};

// カットシーンデータをJSONへ変換する.
nlohmann::json CutSceneEventToJson(const CutSceneEvent& Event);
/**********************************************************
* @brief     : JSONからカットシーンデータを読み取る.
* @param[in] : JsonData 読み取るJSON.
* @param[out]: OutEvent 読み取り先.
* @return    : bool     読み取りに成功した場合はtrue.
**********************************************************/
bool CutSceneEventFromJson(const nlohmann::json& JsonData, CutSceneEvent& OutEvent);
