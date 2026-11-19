#include <cstdint>
#include <limits>
#include <stdexcept>

#include "EntityRegistry.h"

// 検証用コピーでは世代を8ビット、無効Indexを3に縮める.
static_assert(ECS::INVALID_INDEX == 3);
static_assert(sizeof(ECS::Entity{}.Generation) == 1);

int main()
{
	ECS::EntityRegistry registry{};
	ECS::Entity oldest{};
	for (std::uint32_t index{}; index < 3; ++index) {
		ECS::Entity entity{ registry.Create() };
		if (entity.Index != index || registry.AliveCount() != 1) { return 1; }
		if (index == 0) { oldest = entity; }
		for (int generation{ 1 }; generation <= 255; generation += 2) {
			if (entity.Generation != generation || !registry.IsAlive(entity)) { return 2; }
			if (!registry.Destroy(entity) || registry.IsAlive(entity) || registry.AliveCount() != 0) { return 3; }
			if (generation != 255) {
				entity = registry.Create();
				if (entity.Index != index || registry.AliveCount() != 1) { return 4; }
			}
		}
	}
	if (registry.IsAlive(oldest)) { return 5; }
	try { (void)registry.Create(); }
	catch (const std::length_error&) { return registry.AliveCount() == 0 ? 0 : 6; }
	return 7;
}
