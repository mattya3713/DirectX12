#include "20_Resource/ResourceCatalog.h"

int main()
{
	std::string key{ "unchanged" };
	if (ResourceCatalog::TryMakeKey(eResourceCategory::Mesh, "C:relative", key)) { return 1; }
	if (key != "unchanged") { return 2; }
	if (ResourceCatalog::TryMakeKey(eResourceCategory::Mesh, "../escape", key)) { return 3; }
	if (!ResourceCatalog::TryMakeKey(eResourceCategory::Mesh, "a/../b.mmdl", key) || key != "mesh/b.mmdl") { return 4; }
	if (!ResourceCatalog::TryMakeKey(eResourceCategory::Mesh, "a\\b.mmdl", key) || key != "mesh/a/b.mmdl") { return 5; }
	ResourceCatalog catalog{};
	if (!catalog.Register(key) || catalog.Register(key) || !catalog.Contains(key)) { return 6; }
	if (!catalog.Unregister(key) || catalog.Unregister(key) || catalog.Count() != 0) { return 7; }
	return 0;
}