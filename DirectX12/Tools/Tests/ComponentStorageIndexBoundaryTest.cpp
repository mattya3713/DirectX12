#include "ComponentStorage.h"

// 検証用コピーでは密配列のIndexを8ビットへ縮める.
static_assert(sizeof(ECS::Entity{}.Index) == 1);

int main()
{
	ECS::ComponentStorage<int> storage{};
	for (int index{}; index < 130; ++index) {
		const ECS::Entity entity{ static_cast<std::uint8_t>(index), 1 };
		storage.Add(entity, index);
	}
	const ECS::Entity boundary{ 128, 1 };
	const ECS::Entity last{ 129, 1 };
	const ECS::Entity stale{ 128, 3 };
	if (!storage.Has(boundary) || !storage.TryGet(boundary) || *storage.TryGet(boundary) != 128) { return 1; }
	const auto& const_storage{ storage };
	if (!const_storage.TryGet(boundary) || *const_storage.TryGet(boundary) != 128 || const_storage.Has(stale)) { return 5; }
	if (!storage.Remove(boundary) || storage.Has(boundary)) { return 2; }
	if (!storage.Has(last) || !storage.TryGet(last) || *storage.TryGet(last) != 129) { return 3; }
	if (storage.Size() != 129) { return 4; }
	return 0;
}
