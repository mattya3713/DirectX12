#include <memory>
#include <vector>

#include "99_Utility/HealthSystem/HealthSystem.h"

int main()
{
	HealthSystem health{ 100.0f };
	auto damage_owner = std::make_shared<int>(1);
	std::weak_ptr<int> damage_weak = damage_owner;
	bool damage_alive{};
	health.SetOnDamage([owner = std::move(damage_owner), &health, &damage_weak, &damage_alive](float) {
		auto* p_health = &health;
		auto* p_weak = &damage_weak;
		auto* p_alive = &damage_alive;
		p_health->SetOnDamage({});
		*p_alive = !p_weak->expired();
	});
	health.ApplyDamage(1.0f);
	if (!damage_alive || !damage_weak.expired()) { return 1; }

	int replacements{};
	health.SetOnDamage([&health, &replacements](float) {
		auto* p_health = &health;
		auto* p_replacements = &replacements;
		p_health->SetOnDamage([p_replacements](float) { ++*p_replacements; });
		++*p_replacements;
	});
	health.ApplyDamage(1.0f);
	health.ApplyDamage(1.0f);
	if (replacements != 2) { return 5; }
	health.SetOnDamage({});

	auto death_owner = std::make_shared<int>(1);
	std::weak_ptr<int> death_weak = death_owner;
	bool death_alive{};
	health.SetOnDeath([owner = std::move(death_owner), &health, &death_weak, &death_alive]() {
		auto* p_health = &health;
		auto* p_weak = &death_weak;
		auto* p_alive = &death_alive;
		p_health->SetOnDeath({});
		*p_alive = !p_weak->expired();
	});
	health.ApplyDamage(100.0f);
	if (!death_alive || !death_weak.expired()) { return 2; }

	std::vector<int> calls{};
	health.SetHP(100.0f);
	health.SetOnDamage([count = 0, &calls](float) mutable { calls.push_back(++count); });
	health.ApplyDamage(1.0f);
	health.ApplyDamage(1.0f);
	if (calls != std::vector<int>{ 1, 2 }) { return 3; }

	int deaths{};
	health.SetOnDamage([&health, &deaths](float) { health.SetOnDeath([&deaths]() { ++deaths; }); });
	health.ApplyDamage(100.0f);
	if (deaths != 1) { return 4; }
	return 0;
}
