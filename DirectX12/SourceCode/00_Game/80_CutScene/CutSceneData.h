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
struct CutSceneKeyframe final
{
	float Time = 0.0f; // タイムライン上の時刻(秒).

	DirectX::XMFLOAT3 Position    = { 0.0f, 0.0f, 0.0f }; // 位置.
	DirectX::XMFLOAT3 RotationDeg = { 0.0f, 0.0f, 0.0f }; // オイラー角(度).
	DirectX::XMFLOAT3 LookAt      = { 0.0f, 0.0f, 0.0f }; // カメラの注視点.
	float Scale = 1.0f; // 均一スケール.

	MyEasing::Type Easing = MyEasing::Type::Liner; // このキーへ遷移する際の補間.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : カットシーンのトラック.
**********************************************************************************/
struct CutSceneTrack final
{
	eCutSceneTrackType Type = eCutSceneTrackType::Camera; // トラックの種類.
	std::string Name; // トラック名.

	eCutSceneTargetMode TargetMode = eCutSceneTargetMode::ExistingInstance;
	std::string TargetKey;      // ExistingInstance用の解決キー("Player"/"Boss").

	std::string AnimClipName;   // SkinMesh用(空ならアニメ変更なし).
	bool IsLoopAnim = false;    // SkinMesh用(未使用情報. 将来拡張).

	std::string SoundName;      // Sound用(SE名).
	bool IsLoopSound = false; // サウンドをループ再生するか.

	std::vector<CutSceneKeyframe> Keyframes; // タイムライン上のキー.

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
struct CutSceneEvent final
{
	std::string Name; // カットシーン名.
	float TotalDuration = 0.0f; // 再生時間(秒).
	std::vector<CutSceneTrack> Tracks; // 再生するトラック.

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
