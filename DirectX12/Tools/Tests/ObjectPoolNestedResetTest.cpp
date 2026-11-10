#include "99_Utility/ObjectPool/ObjectPool.h"
#include <stdexcept>
struct Item {
    static inline Item* nested{};
    static inline int destroyed_inner{};
    static inline bool release_inner{};
    bool is_inner{};
    Item(ObjectPool<Item>*, bool Inner) : is_inner{ Inner } {}
    ~Item() { if (is_inner) ++destroyed_inner; }
    void Reset(ObjectPool<Item>* pPool, bool Inner) {
        if (!Inner) { nested = pPool->Acquire(pPool, true); if (release_inner) pPool->Release(nested); throw std::runtime_error("outer reset"); }
    }
};
int main() {
    ObjectPool<Item> pool{};
    try { pool.Acquire(&pool, false); return 1; } catch (const std::runtime_error&) {}
    if (!Item::nested || Item::destroyed_inner != 0 || pool.GetActiveCount() != 1 || pool.GetCreatedCount() != 1) return 2;
    pool.Release(Item::nested);
    if (pool.GetActiveCount() != 0 || pool.GetFreeCount() != 1) return 3;
    if (pool.Acquire(&pool, true) != Item::nested || pool.GetCreatedCount() != 1) return 4;
    ObjectPool<Item> second{};
    Item::nested = nullptr;
    Item::release_inner = true;
    try { second.Acquire(&second, false); return 5; } catch (const std::runtime_error&) {}
    if (!Item::nested || Item::destroyed_inner != 0 || second.GetActiveCount() != 0 || second.GetFreeCount() != 1) return 6;
    if (second.Acquire(&second, true) != Item::nested || second.GetCreatedCount() != 1) return 7;
    return 0;
}
