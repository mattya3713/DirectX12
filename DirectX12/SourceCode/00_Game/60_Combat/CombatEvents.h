#pragma once

#include <DirectXMath.h>

class Character;

/**********************************************************************************
* @author    : Coder 朱雀(閃斬 Production Loop).
* @date      : 2026/08/24.
* @brief     : 戦闘イベントの定義.
**********************************************************************************/

// 成立確定時に発行する. アニメーションのタイマーからは発行しない.
// 攻撃ヒット.
struct CombatHitEvent
{
	class Character* Victim = nullptr; // 被弾キャラクター(非所有).
	DirectX::XMFLOAT3 ContactPoint{};  // 接触位置(ワールド座標).
};

// Player被弾. パリィ済みの攻撃は除外する.
struct PlayerDamagedEvent
{
	class Character* Victim = nullptr; // 被弾したPlayer(非所有).
	DirectX::XMFLOAT3 ContactPoint{};  // ヒット接触点(ワールド座標).
};

// パリィ成功.
struct ParrySuccessEvent
{
};
