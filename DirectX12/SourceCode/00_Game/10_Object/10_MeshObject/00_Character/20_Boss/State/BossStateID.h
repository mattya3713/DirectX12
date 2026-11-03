#pragma once

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/13.
* @brief     : Bossのステートを識別するID.
*            : 実装済みのステートのみを列挙する(未実装のIDを先に生やさない).
**********************************************************************************/

namespace BossState {

	enum class eID
	{
		None = 0, // 未初期化、または無効なステートID.

		Idle,          // 戦闘待機.
		Move,          // 間合い調整・8行動の選択.
		Attack,        // 通常斬撃.
		Attack2,       // 互換用. 通常AIでは選ばない.
		BeamAttack,    // レーザー.
		JumpAttack,    // 前進跳躍・着地攻撃.
		SpinAttack,    // 二段の踏み込み斬撃.
		ParryReaction, // パリィされた直後のリアクション(Boss::EnterParryReaction経由でのみ入る. 汎用ChangeStateのswitchには無い).
		Dead,          // 死亡(HPが0になった後. その場に残り続ける).
		MoveContinue,  // 移動の継続.
		Shout,         // 咆哮.
		JumpOnly,      // 跳躍と着地.
		Throwing,      // 投擲.

		_Max
	};

} // namespace BossState
