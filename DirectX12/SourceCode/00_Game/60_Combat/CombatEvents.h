#pragma once

#include <DirectXMath.h>

class Character;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/24.
* @brief     : 戦闘イベントの定義.
**********************************************************************************/

// 成立確定時に発行する. アニメーションのタイマーからは発行しない.
/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/24.
* @brief     : 攻撃ヒットの成立を通知する.
**********************************************************************************/
struct CombatHitEvent final
{
	/**
	 * @brief ヒット情報を初期化する.
	 * @param pVictim : 被弾キャラクター.
	 * @param Point   : ワールド座標の接触位置.
	 */
	CombatHitEvent(Character* pVictim = nullptr, DirectX::XMFLOAT3 Point = {}) noexcept
		: Victim       { pVictim }
		, ContactPoint { Point }
	{
	}

	Character* Victim;               // 被弾キャラクター(非所有).
	DirectX::XMFLOAT3 ContactPoint; // 接触位置(ワールド座標).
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
