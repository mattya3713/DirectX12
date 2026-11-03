#include <cassert>

#include "99_Utility/HealthSystem/HealthSystem.h"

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
}
