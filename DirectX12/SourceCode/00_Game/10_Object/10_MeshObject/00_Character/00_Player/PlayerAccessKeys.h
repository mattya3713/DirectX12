#pragma once

// 前方宣言(鍵を持てる具体クラス).
class Player;
class BattleRuntime;
namespace PlayerState {
	class Idle;
	class Run;
	class DodgeExecute;
	class Combat;
	class AttackCombo_0;
	class AttackCombo_1;
	class AttackCombo_2;
	class Parry;
	class KnockBack;
}

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : Playerへの操作を、意味ごとの「鍵」クラス経由に限定する.
*            : CharacterAccessKeys.hと同じ形(鍵クラスのコンストラクタはprivateで、
*            : friend登録されたクラスだけが生成できる).
* @pattern   : Passkey(Attorney-Client).
**********************************************************************************/

namespace PlayerAccess {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/10.
	* @brief     : プレイヤーの移動方向を変更できるクラスを制限する.
	* @pattern   : Passkey.
	**********************************************************************************/
	class MovementKey final
	{
		friend class PlayerState::Idle;
		friend class PlayerState::Run;
		friend class PlayerState::DodgeExecute;
		friend class PlayerState::Parry; // 直前の移動方向を構えへ持ち越さない.
		friend class PlayerState::KnockBack; // 吹き飛び方向を向かせるため.
		friend class PlayerState::AttackCombo_0; // 突進方向へ向かせるため.
		friend class PlayerState::AttackCombo_1;
		friend class PlayerState::AttackCombo_2;
		friend class PlayerState::Combat; // 共通の突進方向確定処理のため.
		MovementKey() {}
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/10.
	* @brief     : コンボ数と必殺ゲージを変更できるクラスを制限する.
	* @pattern   : Passkey.
	**********************************************************************************/
	class ComboEconomyKey final
	{
		friend class PlayerState::AttackCombo_0;
		friend class PlayerState::AttackCombo_1;
		friend class PlayerState::AttackCombo_2;
		friend class PlayerState::Parry;
		friend class PlayerState::DodgeExecute;
		friend class ::Player; // 攻撃ヒット時の加算・被弾時のリセットを行うため.
		ComboEconomyKey() {}
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/10.
	* @brief     : 必殺ゲージを消費できるクラスを制限する.
	* @pattern   : Passkey.
	**********************************************************************************/
	class FinisherKey final
	{
		friend class ::BattleRuntime;
		FinisherKey() {}
	};

} // namespace PlayerAccess
