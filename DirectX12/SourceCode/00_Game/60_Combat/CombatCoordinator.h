#pragma once

#include <DirectXMath.h>
#include <optional>

#include "00_Game/60_Combat/BossCombatView.h"
#include "00_Game/60_Combat/PlayerCombatView.h"

struct SwordParryImpact;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/13.
* @brief     : PlayerとBossの戦闘演出を仲介する.
* @pattern   : Mediator.
**********************************************************************************/
class CombatCoordinator final
{
public:
	CombatCoordinator() noexcept
		: m_PlayerView { }
		, m_BossView   { }
	{
	}
	~CombatCoordinator() = default;

	CombatCoordinator(const CombatCoordinator&)            = delete;
	CombatCoordinator& operator=(const CombatCoordinator&) = delete;

	/**********************************************************
	* @brief     : 戦闘演出の対象を設定する.
	* @param[in] : PlayerView Playerへの非所有View.
	* @param[in] : BossView   Bossへの非所有View.
	**********************************************************/
	void Initialize(const PlayerCombatView& PlayerView, const BossCombatView& BossView) noexcept;

	// シーン終了時に参照を手放す(寿命の切れたポインタを持ち続けないため).
	void Clear() noexcept;

	// パリィ成立時の演出を開始.
	void OnParrySuccess();
	void OnSwordParrySuccess(const SwordParryImpact& Impact);
	void OnProjectileParrySuccess();

private:
	// 飛び道具の場合はPlayerの位置を維持する.
	void BeginParryReaction(bool PreservePlayerPosition, const SwordParryImpact* pImpact = nullptr);

private:
	std::optional<PlayerCombatView> m_PlayerView; // Playerへの限定公開View.
	std::optional<BossCombatView>   m_BossView;   // Bossへの限定公開View.
};
