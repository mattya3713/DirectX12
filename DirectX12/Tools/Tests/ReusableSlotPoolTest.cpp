#include "99_Utility/ObjectPool/ReusableSlotPool.h"
#include <cstdlib>
#include <new>

static bool g_FailAllocation{};
void* operator new(std::size_t size)
{
	if (g_FailAllocation) { throw std::bad_alloc{}; }
	if (void* p = std::malloc(size)) { return p; }
	throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

int main()
{
	ReusableSlotPool<int> pool{ 2 };
	int* first = pool.Acquire([] { return std::make_unique<int>(7); });
	if (!first || pool.ActiveCount() != 1) { return 1; }
	g_FailAllocation = true;
	try { pool.Return(first); return 2; }
	catch (const std::bad_alloc&) {}
	g_FailAllocation = false;
	if (pool.ActiveCount() != 1 || pool.FreeCount() != 0 || !pool.Owns(first)) { return 3; }
	if (!pool.Return(first) || pool.Return(first)) { return 4; }
	int* reused = pool.Acquire([] { return std::make_unique<int>(8); });
	if (reused != first || *reused != 7 || pool.ReusedCount() != 1) { return 5; }
	g_FailAllocation = true;
	try { pool.Acquire([] { return std::make_unique<int>(9); }); return 6; }
	catch (const std::bad_alloc&) {}
	g_FailAllocation = false;
	if (pool.ActiveCount() != 1 || !pool.Owns(reused)) { return 7; }
	int* second = pool.Acquire([] { return std::make_unique<int>(9); });
	if (!second || pool.Acquire([] { return std::make_unique<int>(10); }) != nullptr) { return 8; }
	if (!pool.Return(reused)) { return 9; }
	pool.PrepareReturn();
	g_FailAllocation = true;
	const bool returned = pool.Return(second);
	g_FailAllocation = false;
	if (!returned || pool.ActiveCount() != 0 || pool.FreeCount() != 2) { return 10; }
	return 0;
}