#include "99_Utility/ECS/ComponentStorage.h"

#include <cstdlib>
#include <new>
#include <stdexcept>

int g_AllocationsBeforeFailure{ -1 }; // 確保を失敗させるまでの回数(-1は無効).

// 指定した回数の後に確保失敗を再現する.
void* operator new(std::size_t Size)
{
	if (g_AllocationsBeforeFailure == 0) { throw std::bad_alloc{}; }
	if (g_AllocationsBeforeFailure > 0) { --g_AllocationsBeforeFailure; }
	if (void* p_memory = std::malloc(Size)) { return p_memory; }
	throw std::bad_alloc{};
}

void operator delete(void* pMemory) noexcept { std::free(pMemory); }
void operator delete(void* pMemory, std::size_t) noexcept { std::free(pMemory); }

int main()
{
	ECS::ComponentStorage<int> storage{};
	const ECS::Entity first{ 0, 1 };
	const ECS::Entity second{ 1, 1 };
	// 追加途中で確保が失敗しても要素を残さない.
	g_AllocationsBeforeFailure = 2;
	try { storage.Add(first, 7); return 1; }
	catch (const std::bad_alloc&) {}
	g_AllocationsBeforeFailure = -1;
	if (storage.Size() != 0 || storage.Has(first)) { return 2; }
	storage.Add(first, 7);
	storage.Add(second, 9);
	if (storage.Size() != 2 || !storage.TryGet(first) || *storage.TryGet(first) != 7) { return 3; }
	storage.Add(first, 8);
	if (storage.Size() != 2 || *storage.TryGet(first) != 8 || storage.Has(ECS::Entity{ 0, 2 })) { return 7; }
	// 別世代と無効なEntityの追加を拒否する.
	try { storage.Add(ECS::Entity{ 0, 2 }, 99); return 8; }
	catch (const std::logic_error&) {}
	try { storage.Add(ECS::Entity{}, 99); return 9; }
	catch (const std::invalid_argument&) {}
	if (storage.Size() != 2 || !storage.TryGet(first) || *storage.TryGet(first) != 8) { return 10; }
	const ECS::ComponentStorage<int>& const_storage{ storage };
	if (!const_storage.TryGet(second) || *const_storage.TryGet(second) != 9) { return 6; }
	if (!storage.Remove(first) || !storage.TryGet(second) || *storage.TryGet(second) != 9) { return 4; }
	if (storage.Size() != 1 || storage.Has(first)) { return 5; }
	// 削除済みIndexを新しい世代で再利用する.
	const ECS::Entity reused{ 0, 2 };
	storage.Add(reused, 12);
	if (!storage.TryGet(reused) || *storage.TryGet(reused) != 12 || storage.Has(first)) { return 11; }
	return 0;
}
