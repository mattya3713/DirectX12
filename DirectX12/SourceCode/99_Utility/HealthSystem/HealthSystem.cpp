#include "HealthSystem.h"

#include <algorithm>

// 初期化.
HealthSystem::HealthSystem(float MaxHP) noexcept
	: m_MaxHP    { std::isfinite(MaxHP) ? (std::max)(MaxHP, 0.0f) : 0.0f }
	, m_MinHP    { 0.0f }
	, m_HP       { m_MaxHP }
	, m_DeathNotifications { 0 }
	, m_OnDamage {}
	, m_OnDeath  {}
{
}

// ダメージを適用する.
void HealthSystem::ApplyDamage(float DamageAmount)
{
	if (!std::isfinite(DamageAmount)) { return; }

	const bool was_alive = IsAlive();
	const std::uint64_t previous_notifications{ m_DeathNotifications };

	m_HP = std::clamp(m_HP - DamageAmount, m_MinHP, m_MaxHP);

	if (m_OnDamage) { m_OnDamage(DamageAmount); }

	// 再入したダメージが通知済みの場合は繰り返さない.
	if (was_alive && !IsAlive() && m_OnDeath && m_DeathNotifications == previous_notifications)
	{
		++m_DeathNotifications;
		m_OnDeath();
	}
}
