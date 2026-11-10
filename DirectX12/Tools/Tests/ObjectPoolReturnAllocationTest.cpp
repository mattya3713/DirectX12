#include "99_Utility/ObjectPool/ObjectPool.h"
#include <cstdlib>
#include <memory>
#include <new>
#include <vector>
namespace { bool g_FailAllocation{}; }
void* operator new(std::size_t Size) { if (g_FailAllocation) throw std::bad_alloc{}; if (void* p = std::malloc(Size)) return p; throw std::bad_alloc{}; }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
struct FailOnReservation {
    static inline int destroyed{};
    FailOnReservation() { g_FailAllocation = true; }
    ~FailOnReservation() { ++destroyed; }
};
struct Nested {
    static inline Nested* inner{};
    Nested(ObjectPool<Nested>* pPool, bool IsInner) {
        if (!IsInner) { inner = pPool->Acquire(pPool, true); }
    }
};
int main() {
    ObjectPool<int> pool{};
    int* first{ pool.Acquire(1) };
    g_FailAllocation = true;
    try { pool.Release(first); }
    catch (const std::bad_alloc&) { g_FailAllocation = false; return 1; }
    g_FailAllocation = false;
    if (pool.GetActiveCount() != 0 || pool.GetFreeCount() != 1) return 2;
    std::vector<std::shared_ptr<int>> held{};
    for (int i{}; i != 8; ++i) held.push_back(pool.AcquireShared(i));
    g_FailAllocation = true;
    held.clear();
    g_FailAllocation = false;
    if (pool.GetActiveCount() != 0 || pool.GetFreeCount() != 8) return 3;
    for (int i{}; i != 8; ++i) held.push_back(pool.AcquireShared(i));
    if (pool.GetActiveCount() != 8 || pool.GetCreatedCount() != 8) return 4;
    ObjectPool<FailOnReservation> failing{};
    try { failing.Acquire(); g_FailAllocation = false; return 5; }
    catch (const std::bad_alloc&) { g_FailAllocation = false; }
    if (failing.GetActiveCount() != 0 || failing.GetFreeCount() != 0 ||
        failing.GetCreatedCount() != 0 || FailOnReservation::destroyed != 1) return 6;
    ObjectPool<Nested> nested_pool{};
    Nested* outer{ nested_pool.Acquire(&nested_pool, false) };
    if (!outer || !Nested::inner || nested_pool.GetActiveCount() != 2) return 7;
    g_FailAllocation = true;
    nested_pool.Release(outer);
    nested_pool.Release(Nested::inner);
    g_FailAllocation = false;
    if (nested_pool.GetActiveCount() != 0 || nested_pool.GetFreeCount() != 2) return 8;
    return 0;
}
