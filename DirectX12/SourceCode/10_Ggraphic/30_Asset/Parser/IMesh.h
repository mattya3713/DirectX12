#pragma once

#include <string>

struct Transform;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/14.
* @brief     : メッシュの描画とアニメーション操作の共通窓口.
**********************************************************************************/

class IMesh
{
public:
	virtual ~IMesh() = default;

	virtual void Update() = 0;
	virtual void Draw() = 0;
	virtual void SetWorldTransform(const Transform& InTransform) = 0;
	virtual void PlayNamedClip(const std::string& ClipName) = 0;
	// 外部からActionFrameを指定して姿勢を固定する.
	virtual void SetCurrentFrame(float ActionFrame) = 0;
	// 現在のアニメーション内再生位置を秒で取得する(クリップ未再生なら0).
	virtual float GetCurrentAnimationSeconds() const = 0;

	// アニメーション再生速度の倍率を設定する(未対応の実装は何もしない).
	virtual void SetPlaybackSpeed(float /*Speed*/) {}
	// ループ再生を設定する(未対応の場合は何もしない).
	virtual void SetAnimationLooping(bool /*Loop*/) {}
	/**********************************************************
	* @brief     : 二つのアニメーションを合成する.
	* @param[in] : First  一つ目のクリップ名.
	* @param[in] : Second 二つ目のクリップ名.
	* @param[in] : Weight 合成の重み.
	* @return    : 合成できる場合はtrue. 未対応の場合はfalse.
	**********************************************************/
	virtual bool SetAnimationBlend(const std::string& /*First*/, const std::string& /*Second*/, float /*Weight*/) { return false; }
	// 足IKの有効・無効を設定する(未対応の場合は何もしない).
	virtual void SetFootIKEnabled(bool /*Enabled*/) {}

	// バインドポーズでのY軸方向の高さ.
	virtual float GetLocalHeight() const = 0;
#if _DEBUG
	virtual void DrawFootIKDebug() const {}
#endif
};
