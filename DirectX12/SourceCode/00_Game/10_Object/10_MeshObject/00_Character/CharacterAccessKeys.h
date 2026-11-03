#pragma once

class Player;
class Enemy;
class Boss;
class PooledEnemyFactory;

namespace CharacterAccess {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/10.
	* @brief     : ダメージ操作用の鍵.
	* @pattern   : Passkey.
	**********************************************************************************/

	class DamageKey final
	{
		friend class Player;
		friend class Enemy;
		friend class Boss;

		DamageKey() {}
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/10.
	* @brief     : 敵の再利用時に命中履歴を消去するための鍵.
	* @pattern   : Passkey.
	**********************************************************************************/

	class ReuseKey final
	{
		friend class PooledEnemyFactory;

		ReuseKey() {}
	};

} // namespace CharacterAccess
