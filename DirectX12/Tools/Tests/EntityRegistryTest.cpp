#include "99_Utility/ECS/EntityRegistry.h"

#include <cstdlib>
#include <new>

bool g_FailAllocation{ false };

void* operator new(std::size_t Size)
{
	if (g_FailAllocation) { throw std::bad_alloc{}; }
	if (void* p_memory = std::malloc(Size)) { return p_memory; }
	throw std::bad_alloc{};
}

void operator delete(void* pMemory) noexcept { std::free(pMemory); }
void operator delete(void* pMemory, std::size_t) noexcept { std::free(pMemory); }

int main()
{
	ECS::EntityRegistry registry{};
	const ECS::Entity first{ registry.Create() };
	if (!registry.IsAlive(first) || registry.AliveCount() != 1) { return 1; }
	g_FailAllocation = true;
	try { registry.Destroy(first); return 2; }
	catch (const std::bad_alloc&) {}
	g_FailAllocation = false;
	if (!registry.IsAlive(first) || registry.AliveCount() != 1) { return 3; }
	if (!registry.Destroy(first) || registry.Destroy(first) || registry.IsAlive(first)) { return 4; }
	const ECS::Entity destroyed_generation{ first.Index, first.Generation + 1u };
	if (registry.IsAlive(destroyed_generation) || registry.Destroy(destroyed_generation) || registry.AliveCount() != 0) { return 7; }
	const ECS::Entity reused{ registry.Create() };
	if (reused.Index != first.Index || reused.Generation == first.Generation) { return 5; }
	if (!registry.IsAlive(reused) || registry.IsAlive(first) || registry.AliveCount() != 1) { return 6; }
	return 0;
}
