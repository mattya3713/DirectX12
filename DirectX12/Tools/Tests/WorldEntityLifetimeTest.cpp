#include "99_Utility/ECS/World.h"

#include <stdexcept>

int main()
{
	ECS::World world{};
	const ECS::Entity first{ world.CreateEntity() };
	world.AddComponent<int>(first, 10);
	if (!world.DestroyEntity(first)) { return 1; }
	world.AddComponent<int>(first, 11);
	world.FlushDestroyed();
	const ECS::Entity current{ world.CreateEntity() };
	if (current.Index != first.Index || current.Generation == first.Generation) { return 2; }
	world.AddComponent<int>(current, 20);
	try { world.AddComponent<int>(first, 30); return 3; }
	catch (const std::invalid_argument&) {}
	const int* p_current{ world.GetComponent<int>(current) };
	if (!p_current || *p_current != 20 || world.GetComponent<int>(first)) { return 4; }
	try { world.AddComponent<int>(ECS::Entity{}, 1); return 5; }
	catch (const std::invalid_argument&) {}
	return 0;
}
