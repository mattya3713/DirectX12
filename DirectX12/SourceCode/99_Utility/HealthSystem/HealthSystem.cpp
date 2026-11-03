#include "HealthSystem.h"

#include <algorithm>

// 初期化.
HealthSystem::HealthSystem(float MaxHP) noexcept
	: m_MaxHP    { std::isfinite(MaxHP) ? (std::max)(MaxHP, 0.0f) : 0.0f }
	, m_MinHP    { 0.0f }
	, m_HP       { m_MaxHP }
	, m_OnDamage {}
	, m_OnDeath  {}
{
}

// ダメージを適用する.
void HealthSystem::ApplyDamage(float DamageAmount)
{
	if (!std::isfinite(DamageAmount)) { return; }

	const bool was_alive = IsAlive();

	m_HP = std::clamp(m_HP - DamageAmount, m_MinHP, m_MaxHP);

	if (m_OnDamage) { m_OnDamage(DamageAmount); }

	// 生存→死亡に変化した瞬間だけ呼ぶ(死亡後の追撃で何度も呼ばれないようにする).
	if (was_alive && !IsAlive() && m_OnDeath)
	{
		m_OnDeath();
	}
}
