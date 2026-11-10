#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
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

	HealthSystem(const HealthSystem&)            = delete;
	HealthSystem& operator=(const HealthSystem&) = delete;

	// HPを更新してダメージ・死亡を通知する(非有限値は無視).
	void ApplyDamage(float DamageAmount) override;

public:
	// 最大HPの設定(非有限値は無視).
	float GetMaxHP() const noexcept override { return m_MaxHP; }
	void SetMaxHP(float MaxHP) noexcept
	{
		if (!std::isfinite(MaxHP)) { return; }
		m_MaxHP = (std::max)(MaxHP, 0.0f);
		m_MinHP = (std::min)(m_MinHP, m_MaxHP);
		m_HP = (std::min)(m_HP, m_MaxHP);
	}

	// HPの設定(通知とダメージ下限を通さず、非有限値は無視).
	float GetHP() const noexcept override { return m_HP; }
	void SetHP(float HP) noexcept { if (std::isfinite(HP)) { m_HP = std::clamp(HP, 0.0f, m_MaxHP); } }

	// ダメージ下限の設定(非有限値は無視).
	void SetMinHP(float MinHP) noexcept { if (std::isfinite(MinHP)) { m_MinHP = std::clamp(MinHP, 0.0f, m_MaxHP); } }

	// 生存しているか.
	bool IsAlive() const noexcept override { return m_HP > 0.0f; }

	// ダメージ通知の設定(nullのハンドラは解除).
	void SetOnDamage(DamageCallback Callback) override
	{
		if (!Callback) { m_OnDamage = nullptr; return; }
		m_OnDamage = std::make_shared<DamageCallback>(std::move(Callback));
	}
	// 死亡通知の設定(nullのハンドラは解除).
	void SetOnDeath(DeathCallback Callback) override
	{
		if (!Callback) { m_OnDeath = nullptr; return; }
		m_OnDeath = std::make_shared<DeathCallback>(std::move(Callback));
	}

private:
	float m_MaxHP;	// 最大HP.
	float m_MinHP;	// ダメージ下限(この値未満には下がらない. 撃破シーケンス用).
	float m_HP;		// 現在HP.
	std::uint64_t m_DeathNotifications; // 死亡通知の回数.

	std::shared_ptr<DamageCallback>	m_OnDamage;	// ダメージを受けた時に呼ばれる.
	std::shared_ptr<DeathCallback>	m_OnDeath;	// 死亡した瞬間に呼ばれる.
};
