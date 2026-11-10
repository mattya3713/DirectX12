#pragma once

#include <functional>
#include <string>
#include <vector>

#include "00_Game/80_CutScene/CutSceneData.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : カットシーンのトラックを再生する.
**********************************************************************************/

class CutScenePlayer final
{
public:
	CutScenePlayer();
	~CutScenePlayer() = default;

	CutScenePlayer(const CutScenePlayer&)            = delete;
	CutScenePlayer& operator=(const CutScenePlayer&) = delete;

	/**********************************************************
	* @brief     : 名前を指定してカットシーンを再生する.
	* @param[in] : CutSceneName 読み込むカットシーン名.
	* @param[in] : OnFinished   再生完了時の処理.
	* @return    : bool         再生を開始できた場合はtrue.
	**********************************************************/
	bool Play(const std::string& CutSceneName, std::function<void()> OnFinished = nullptr);

	/**********************************************************
	* @brief     : カットシーンデータを直接再生する.
	*            : 再生中のループSEはStopまで引き継ぐ.
	* @param[in] : Event            再生するデータ. 再生時間は有限値.
	* @param[in] : OnFinished       再生完了時の処理.
	* @param[in] : CameraFovDegrees カメラの視野角(度).
	* @return    : bool             再生を開始できた場合はtrue.
	**********************************************************/
	bool PlayEvent(const CutSceneEvent& Event, std::function<void()> OnFinished = nullptr, float CameraFovDegrees = 35.0f);

	// 再生を中断し、記録した名前のループSEを停止する.
	void Stop();

	// 毎フレーム呼ぶ(再生中のみ処理. 一時停止中は呼び元で制御すること).
	void Update(float DeltaTime);

	bool IsPlaying() const noexcept { return m_IsPlaying; }
	float GetElapsedTime() const noexcept { return m_ElapsedTime; }

private:
	// トラックの開始処理(アニメ切替・SE再生・カメラOneShot起動).
	void BeginTrack(const CutSceneTrack& Track);

	/**********************************************************
	* @brief     : キーフレームを補間し、対象へ反映する.
	* @param[in] : Track   再生中のトラック.
	* @param[in] : Elapsed タイムラインの経過時間(秒).
	**********************************************************/
	void ProcessSkinMeshTrack(const CutSceneTrack& Track, float Elapsed);

private:
	std::vector<CutSceneTrack> m_Tracks;            // 再生中のトラック(コピー).
	std::vector<bool>          m_TrackStarted;      // 各トラックの開始済みフラグ.
	std::string                m_EventName;         // 再生中のイベント名.
	float                      m_TotalDuration;     // 再生時間(秒).
	float                      m_ElapsedTime;       // 経過時間(秒).
	float                      m_CameraFovDegrees; // カメラの視野角(度).
	bool                       m_IsPlaying;         // 再生中か.
	std::function<void()>      m_OnFinished;        // 再生完了時の処理.

	std::vector<std::string> m_ActiveLoopSoundNames; // 再生したループSE名(Stop()で名前を指定して停止).
	bool                     m_TargetResolveWarned;   // 対象未解決の警告を出したか.
};
