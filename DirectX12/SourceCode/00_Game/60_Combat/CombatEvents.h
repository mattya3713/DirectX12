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
	/**********************************************************
	* @brief     : ヒット情報を初期化.
	* @param[in] : pVictim 被弾キャラクター(非所有).
	* @param[in] : Point   接触位置(ワールド座標).
	**********************************************************/
	CombatHitEvent(Character* pVictim = nullptr, DirectX::XMFLOAT3 Point = {}) noexcept
		: Victim       { pVictim }
		, ContactPoint { Point }
	{
	}

	Character* Victim;               // 被弾キャラクター(非所有).
	DirectX::XMFLOAT3 ContactPoint; // 接触位置(ワールド座標).
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/24.
* @brief     : Playerの被弾を通知する(パリィ済みの攻撃は除く).
**********************************************************************************/
struct PlayerDamagedEvent final
{
	/**
	 * @brief 被弾情報を初期化する.
	 * @param pVictim : 被弾キャラクター.
	 * @param Point   : ワールド座標の接触位置.
	 */
	PlayerDamagedEvent(Character* pVictim = nullptr, DirectX::XMFLOAT3 Point = {}) noexcept
		: Victim       { pVictim }
		, ContactPoint { Point }
	{
	}

	Character* Victim;              // 被弾したPlayer(非所有).
	DirectX::XMFLOAT3 ContactPoint; // 接触位置(ワールド座標).
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/24.
* @brief     : パリィの成功を通知する.
**********************************************************************************/
struct ParrySuccessEvent final
{
};
