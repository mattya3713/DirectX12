#pragma once

#include <DirectXMath.h>
#include <string>

/**********************************************************************************
* @brief     : ScreenTextシステム用EventBusイベント定義.
*            : ダメージ数値ポップアップとボス名表示の2種を定義する.
*            : 後続用途(台詞テロップ・Tips等)はこのファイルに追記して使う.
**********************************************************************************/

// ダメージ数値を画面上に一時表示する(ヒット成立時に発行).
// ScreenPos: 表示先の画面座標(ピクセル). Damageが0以下の場合は表示をスキップしてよい.
// IsWorldPosition=trueの場合はWorldPositionを現在のカメラで投影した位置へ表示する.
struct DamagePopupEvent
{
	int   Damage          = 0;
	float ScreenX         = 0.0f;
	float ScreenY         = 0.0f;
	DirectX::XMFLOAT3 WorldPosition = {};
	bool  IsWorldPosition = false;
};

// ボス名を画面中央に一時表示する(戦闘開始時に発行).
struct BossNameEvent
{
	std::string BossName; // 表示する文字列(UTF-8).
};