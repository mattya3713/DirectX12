#pragma once

#include <string>
#include <DirectXMath.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/27.
* @brief     : ダメージ数値の表示イベント.
**********************************************************************************/

struct DamagePopupEvent
{
	int   Damage          = 0;    // ダメージ量.
	float ScreenX         = 0.0f; // 画面上のX座標(ピクセル).
	float ScreenY         = 0.0f; // 画面上のY座標(ピクセル).
	DirectX::XMFLOAT3 WorldPosition = {}; // ワールド座標.
	bool  IsWorldPosition = false; // ワールド座標を投影して表示するか.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/27.
* @brief     : ボス名の表示イベント.
**********************************************************************************/

struct BossNameEvent
{
	std::string BossName; // 表示名(UTF-8).
};
