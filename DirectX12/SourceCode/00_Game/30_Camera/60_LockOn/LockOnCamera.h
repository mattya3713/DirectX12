#pragma once

#include "00_Game/30_Camera/00_Base/CameraBase.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : Playerを追従しつつ常にBossを注視するロックオンカメラ.
**********************************************************************************/

class LockOnCamera final
	: public CameraBase
{
public:
	LockOnCamera();
	~LockOnCamera() override = default;

	virtual void Update() override;
	virtual void OnActivated() override;

	// 追従対象(Player)の座標を設定(毎フレーム呼び出す想定).
	void SetPlayerPosition(const DirectX::XMFLOAT3& Position) noexcept;
	// 注視対象(Boss)の座標を設定(毎フレーム呼び出す想定).
	void SetBossPosition(const DirectX::XMFLOAT3& Position) noexcept;
	/**********************************************************
	* @brief     : 被写体の高さを設定.
	* @param[in] : PlayerHeight Playerの高さ.
	* @param[in] : BossHeight   Bossの高さ.
	**********************************************************/
	void SetSubjectHeights(float PlayerHeight, float BossHeight) noexcept;
	// Boss注視点の高さオフセットの設定.
	void SetLookOffset(const DirectX::XMFLOAT3& Offset) noexcept;
	// Playerからの追従距離の設定.
	void SetDistance(float Distance) noexcept;
	// カメラの高さオフセットの設定.
	void SetHeight(float Height) noexcept;
	// 追従補間速度の設定(大きいほど速く追いつく).
	void SetFollowSpeed(float Speed) noexcept;

private:
	// 環境変数で明示有効時だけ使う比較用の周回更新.
	void UpdateFramingCompare();

private:
	DirectX::XMFLOAT3 m_PlayerPosition;	// 追従対象(Player)の座標.
	DirectX::XMFLOAT3 m_BossPosition;	// 注視対象(Boss)の座標.
	DirectX::XMFLOAT3 m_LookOffset;		// Boss注視点オフセット.
	DirectX::XMFLOAT2 m_LastDirection;	// 直前フレームの水平方向(方向確定不能時の維持用).
	float             m_Distance;     // Player後方への距離.
	float             m_Height;       // Playerからの高さオフセット.
	float             m_FollowSpeed;  // 位置補間速度(1/秒).
	float             m_LookLerp;     // 注視点の補間率.
	float             m_PlayerHeight; // Playerの高さ.
	float             m_BossHeight;   // Bossの高さ.
	bool              m_IsInitialized;           // 初回Update直後のスナップ用.
	bool              m_IsFramingCompareEnabled; // 画面間隔の比較用周回が有効か.
	float             m_CompareAngle;       // 現在の周回角(ラジアン).
	float             m_CompareTargetAngle; // 目標の周回角(ラジアン).
};
