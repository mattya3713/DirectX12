#include <cassert>

#include <limits>
#include <type_traits>

#include "99_Utility/HealthSystem/HealthSystem.h"

static_assert(!std::is_copy_constructible_v<HealthSystem>);
static_assert(!std::is_copy_assignable_v<HealthSystem>);

int main()
{
	HealthSystem health { 100.0f };
	int deaths {};
	health.SetOnDeath([&deaths]() { ++deaths; });
	health.SetMinHP(10.0f);
	health.ApplyDamage(500.0f);
	assert(health.GetHP() == 10.0f && deaths == 0);
	health.SetMinHP(0.0f);
	health.ApplyDamage(10.0f);
	health.ApplyDamage(1.0f);
	assert(health.GetHP() == 0.0f && deaths == 1);

	health.SetMaxHP(100.0f);
	health.SetHP(100.0f);
	health.SetMinHP(80.0f);
	health.SetMaxHP(20.0f);
	health.ApplyDamage(1.0f);
	assert(health.GetHP() == 20.0f);
	health.SetMaxHP(-1.0f);
	health.SetHP(1.0f);
	health.ApplyDamage(1.0f);
	assert(health.GetMaxHP() == 0.0f && health.GetHP() == 0.0f);
	HealthSystem invalid { -1.0f };
	invalid.SetMinHP(1.0f);
	invalid.ApplyDamage(1.0f);
	assert(invalid.GetMaxHP() == 0.0f && invalid.GetHP() == 0.0f);

	const float nan { std::numeric_limits<float>::quiet_NaN() };
	const float infinity { std::numeric_limits<float>::infinity() };
	HealthSystem invalid_initial { nan };
	assert(invalid_initial.GetMaxHP() == 0.0f && invalid_initial.GetHP() == 0.0f);
	HealthSystem infinite_initial { infinity };
	assert(infinite_initial.GetMaxHP() == 0.0f && infinite_initial.GetHP() == 0.0f);
	HealthSystem finite { 100.0f };
	int notifications {};
	finite.SetOnDamage([&notifications](float) { ++notifications; });
	finite.SetMaxHP(nan);
	finite.SetMaxHP(infinity);
	finite.SetMaxHP(-infinity);
	finite.SetHP(nan);
	finite.SetHP(infinity);
	finite.SetHP(-infinity);
	finite.SetMinHP(nan);
	finite.SetMinHP(infinity);
	finite.SetMinHP(-infinity);
	finite.ApplyDamage(nan);
	finite.ApplyDamage(infinity);
	finite.ApplyDamage(-infinity);
	assert(finite.GetMaxHP() == 100.0f && finite.GetHP() == 100.0f && notifications == 0);
	finite.ApplyDamage(10.0f);
	assert(finite.GetHP() == 90.0f && notifications == 1);

	HealthSystem reentrant{ 100.0f };
	int reentrant_deaths{};
	int reentrant_damage{};
	reentrant.SetOnDeath([&]() { ++reentrant_deaths; });
	reentrant.SetOnDamage([&](float) {
		if (++reentrant_damage == 1) { reentrant.ApplyDamage(100.0f); }
	});
	reentrant.ApplyDamage(1.0f);
	assert(reentrant.GetHP() == 0.0f && reentrant_damage == 2 && reentrant_deaths == 1);
	reentrant.SetOnDamage({});
	reentrant.SetHP(100.0f);
	reentrant.ApplyDamage(100.0f);
	assert(reentrant_deaths == 2);

	HealthSystem callback_kill{ 100.0f };
	int callback_deaths{};
	callback_kill.SetOnDeath([&]() { ++callback_deaths; });
	callback_kill.SetOnDamage([&](float) { callback_kill.SetHP(0.0f); });
	callback_kill.ApplyDamage(1.0f);
	assert(callback_deaths == 1);

	HealthSystem callback_heal{ 100.0f };
	int healed_deaths{};
	callback_heal.SetOnDeath([&]() { ++healed_deaths; });
	callback_heal.SetOnDamage([&](float) { callback_heal.SetHP(100.0f); });
	callback_heal.ApplyDamage(100.0f);
	assert(callback_heal.GetHP() == 100.0f && healed_deaths == 0);

	HealthSystem revival{ 100.0f };
	int revival_deaths{};
	revival.SetOnDeath([&]() { ++revival_deaths; revival.SetHP(100.0f); });
	revival.ApplyDamage(100.0f);
	revival.ApplyDamage(100.0f);
	assert(revival_deaths == 2 && revival.GetHP() == 100.0f);
}
