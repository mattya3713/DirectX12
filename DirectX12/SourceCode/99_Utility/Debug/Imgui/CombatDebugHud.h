#pragma once



class Player;
class Boss;

#if _DEBUG

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 開発用戦闘状態表示(Combat Debug HUD. _DEBUG限定).
*            : Player/BossのHP・現在State・Playerのコンボ数/必殺ゲージ・
*            : GameTimeのTimeScale・Attack/Damage/Parryコライダーの有効状態を
*            : ImGui一覧表示する。Releaseビルドでは完全に無効(何も残らない).
**********************************************************************************/
class CombatDebugHud final
{
public:
	/**********************************************************
	* @brief     : 戦闘状態を表示する.
	* @param[in] : pPlayer プレイヤー. nullptrの場合は表示しない.
	* @param[in] : pBoss   ボス. nullptrの場合は表示しない.
	**********************************************************/
	static void Draw(const Player* pPlayer, const Boss* pBoss);

	// 表示状態への参照(Debug Windowsパネルのチェックボックスから直接束縛する).
	static bool& OpenRef() noexcept { return ms_bOpen; }

private:
	static bool ms_bOpen; // 表示中か(既定は非表示. Debug Windowsパネルから切り替える).
};

#endif // _DEBUG
