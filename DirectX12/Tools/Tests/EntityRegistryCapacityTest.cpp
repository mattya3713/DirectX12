#include <stdexcept>
#include "EntityRegistry.h"

// テスト用に無効Indexを3へ縮めたコピーに対して実行する.
static_assert(ECS::kInvalidIndex == 3);

int main()
{
	ECS::EntityRegistry registry{};
	const auto first{ registry.Create() };
	const auto second{ registry.Create() };
	const auto third{ registry.Create() };
	if (!registry.IsAlive(first) || !registry.IsAlive(second) || !registry.IsAlive(third)) { return 1; }
	bool limit_rejected{};
	try { (void)registry.Create(); }
	catch (const std::length_error&) { limit_rejected = true; }
	if (!limit_rejected || registry.AliveCount() != 3 || !registry.IsAlive(first)) { return 2; }
	if (!registry.Destroy(second)) { return 3; }
	const auto reused{ registry.Create() };
	if (reused.Index != second.Index || reused.Generation == second.Generation || !registry.IsAlive(reused)) { return 4; }
	if (registry.AliveCount() != 3) { return 5; }
	return 0;
}
