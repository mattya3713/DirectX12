#include "99_Utility/ECS/World.h"

#include <stdexcept>

int main()
{
	ECS::World world{};
	if (!world.GetSystemName(0).empty()) { return 11; }
	const ECS::Entity first{ world.CreateEntity() };
	world.AddComponent<int>(first, 10);
	if (!world.DestroyEntity(first)) { return 1; }
	// 破棄予約は重複できず、生存判定には即座に反映される.
	if (world.IsAlive(first) || world.DestroyEntity(first)) { return 14; }
	// コンポーネントは実際の破棄まで参照・追加できる.
	if (!world.GetComponent<int>(first) || *world.GetComponent<int>(first) != 10) { return 15; }
	world.AddComponent<int>(first, 11);
	world.FlushDestroyed();
	if (world.GetComponent<int>(first) || world.IsAlive(first)) { return 16; }
	const ECS::Entity current{ world.CreateEntity() };
	if (current.Index != first.Index || current.Generation == first.Generation) { return 2; }
	world.AddComponent<int>(current, 20);
	try { world.AddComponent<int>(first, 30); return 3; }
	catch (const std::invalid_argument&) {}
	const int* p_current{ world.GetComponent<int>(current) };
	if (!p_current || *p_current != 20 || world.GetComponent<int>(first)) { return 4; }
	try { world.AddComponent<int>(ECS::Entity{}, 1); return 5; }
	catch (const std::invalid_argument&) {}
	int order{ 0 };
	world.AddSystem("first", [&order](ECS::World&, float) { order = order * 10 + 1; });
	world.AddSystem("second", [&order](ECS::World&, float) { order = order * 10 + 2; });
	world.RunSystems(0.25f);
	if (order != 12 || world.GetSystemCount() != 2 || world.GetSystemName(1) != "second") { return 6; }
	if (!world.GetSystemName(world.GetSystemCount()).empty()) { return 12; }
	if (world.GetSystemExecutionSeconds(0) < 0.0f) { return 7; }
	ECS::World guarded{};
	int rejected{ 0 };
	guarded.AddSystem("guard", [&rejected](ECS::World& Current, float) {
		try { Current.AddSystem("nested", {}); }
		catch (const std::logic_error&) { ++rejected; }
		try { Current.Shutdown(); }
		catch (const std::logic_error&) { ++rejected; }
		try { Current.RunSystems(0.0f); }
		catch (const std::logic_error&) { ++rejected; }
	});
	guarded.RunSystems(0.0f);
	if (rejected != 3 || guarded.GetSystemCount() != 1) { return 8; }
	guarded.AddSystem("after", {});
	guarded.Shutdown();
	if (guarded.GetSystemCount() != 0) { return 9; }
	if (!guarded.GetSystemName(0).empty()) { return 13; }
	ECS::World throws{};
	int throw_count{ 0 };
	int after_throws{ 0 };
	throws.AddSystem("throw", [&throw_count](ECS::World&, float) { if (throw_count++ == 0) { throw std::runtime_error("test"); } });
	throws.AddSystem("after", [&after_throws](ECS::World&, float) { ++after_throws; });
	try { throws.RunSystems(0.0f); return 10; }
	catch (const std::runtime_error&) {}
	// 例外で中断した実行では、以降のSystemは実行されない.
	if (throw_count != 1 || after_throws != 0) { return 17; }
	// 1度目だけ例外を送出し、2度目は両Systemが実行される.
	throws.RunSystems(0.0f);
	if (throw_count != 2 || after_throws != 1) { return 18; }
	throws.Shutdown();
	return 0;
}
