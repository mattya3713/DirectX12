#include "99_Utility/ECS/World.h"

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
	ECS::World world{};
	const ECS::Entity entity{ world.CreateEntity() };
	world.AddComponent<int>(entity, 42);
	if (!world.DestroyEntity(entity)) { return 1; }
	g_FailAllocation = true;
	try { world.FlushDestroyed(); return 2; }
	catch (const std::bad_alloc&) {}
	g_FailAllocation = false;
	const int* p_component{ world.GetComponent<int>(entity) };
	if (!p_component || *p_component != 42 || world.GetAliveEntityCount() != 1) { return 3; }
	world.FlushDestroyed();
	if (world.GetComponent<int>(entity) || world.GetAliveEntityCount() != 0) { return 4; }
	const ECS::Entity reused{ world.CreateEntity() };
	if (reused.Index != entity.Index || reused.Generation == entity.Generation) { return 5; }
	return 0;
}
