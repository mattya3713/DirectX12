#pragma once

#include <algorithm>
#include <utility>

#include "99_Utility/HealthSystem/IHealthSystem.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : HPとダメージ・死亡通知の管理.
**********************************************************************************/

class HealthSystem final : public IHealthSystem
{
public:
	explicit HealthSystem(float MaxHP = 100.0f) noexcept;
	~HealthSystem() override = default;

	// 最大HPの取得.
	float GetMaxHP() const noexcept override { return m_MaxHP; }

	// ダメージで残すHPの下限. 必殺の撃破待ちに使う.
	void SetMinHP(float MinHP) noexcept { m_MinHP = std::clamp(MinHP, 0.0f, m_MaxHP); }
	// ダメージ下限と通知を通さずHPを設定する.
	void SetHP(float HP) noexcept { m_HP = std::clamp(HP, 0.0f, m_MaxHP); }
	// 現在HPの取得.
	float GetHP() const noexcept override { return m_HP; }
	// 生存しているか.
	bool IsAlive() const noexcept override { return m_HP > 0.0f; }
	// HP更新後にダメージ通知し、その後で死亡を判定する.
	void ApplyDamage(float DamageAmount) override;

	// ダメージを受けた時のコールバックを設定する.
	void SetOnDamage(DamageCallback Callback) override { m_OnDamage = std::move(Callback); }
	// 死亡した瞬間のコールバックを設定する.
	void SetOnDeath(DeathCallback Callback) override { m_OnDeath = std::move(Callback); }

	// 最大HPを変え、現在HPも新しい上限へ丸める.
	void SetMaxHP(float MaxHP) noexcept { m_MaxHP = (std::max)(MaxHP, 0.0f); m_MinHP = (std::min)(m_MinHP, m_MaxHP); m_HP = (std::min)(m_HP, m_MaxHP); }

private:
	float m_MaxHP;	// 最大HP.
	float m_MinHP = 0.0f;	// ダメージ下限(この値未満には下がらない. 撃破シーケンス用).
	float m_HP;		// 現在HP.

	DamageCallback	m_OnDamage;	// ダメージを受けた時に呼ばれる.
	DeathCallback	m_OnDeath;	// 死亡した瞬間に呼ばれる.
};
