#pragma once

#include <cstddef>
#include <functional>
#include <vector>

#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "99_Utility/Math/Easing/Easing.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/13.
* @brief     : カメラのキーフレーム1つ分のデータ.
*            : Durationは直前キーフレームからの遷移時間(秒)で、先頭要素では未使用.
**********************************************************************************/
struct CameraKeyframe final
{
	DirectX::XMFLOAT3 Position; // カメラ位置.
	DirectX::XMFLOAT3 Look;     // 注視点.
	float             FovY;     // 垂直視野角(ラジアン).
	float             Duration; // 直前からの遷移時間(秒).
	MyEasing::Type    Easing = MyEasing::Type::Liner; // 補間の種類.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/13.
* @brief     : 決められたキーフレーム列を順に再生する演出用カメラ(パリィ演出等).
*            : 再生終了時にOnFinishedを呼び出す(元のカメラへ戻す責務は呼び出し側が持つ).
**********************************************************************************/

class KeyframeCamera final
	: public CameraBase
{
public:
	/**********************************************************
	* @brief     : 再生するキーフレームを設定.
	* @param[in] : Keyframes         再生するキーフレーム列.
	* @param[in] : IsRelativeToFirst 先頭以外の位置と注視点を相対値として扱うか(FovYは常に絶対値).
	* @param[in] : OnFinished        再生終了時の処理.
	**********************************************************/
	KeyframeCamera(std::vector<CameraKeyframe> Keyframes, bool IsRelativeToFirst, std::function<void()> OnFinished);
	virtual ~KeyframeCamera() override;

	virtual void Update() override;

private:
	void Finish();

private:
	std::vector<CameraKeyframe> m_Keyframes;
	std::function<void()>       m_OnFinished;

	std::size_t m_SegmentIndex;		// 再生中の区間(m_Keyframes[SegmentIndex-1] → [SegmentIndex]).
	float       m_SegmentElapsed;	// 現在区間の経過時間(秒).
	bool        m_IsFinished;       // 再生が終了したか.
};
