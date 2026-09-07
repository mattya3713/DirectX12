#pragma once

#include "00_Game/30_Camera/00_Base/CameraBase.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/07.
* @brief     : 自由に飛び回れるデバッグ用カメラ(視点と注視点が常に平行移動する).
**********************************************************************************/

class DebugCamera final
	: public CameraBase
{
public:
	DebugCamera();
	virtual ~DebugCamera() override;

	virtual void Update() override;

	// 毎フレーム更新(HasInputFocusがfalseの間は回転・移動・ホイールを一切処理しない.
	// 行列の再計算だけは行うため、毎フレーム呼ぶ必要がある).
	void Update(bool HasInputFocus);

	// 移動速度の設定.
	void SetMoveSpeed(float Speed) noexcept;

	// 指定座標へ注視点を向け、現在の向きを保ったまま一定距離まで後退する.
	void FocusOn(const DirectX::XMFLOAT3& Target) noexcept;

private:
	float m_MoveSpeed;		// 移動速度.
	float m_SlowMoveSpeed;	// Shift押下時の低速移動速度.
	bool  m_IsRotating;		// 前フレームで右ドラッグ回転中だったか(押下開始・解放の検出用).
};
