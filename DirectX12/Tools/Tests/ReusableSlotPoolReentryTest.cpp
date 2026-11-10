#include "99_Utility/ObjectPool/ReusableSlotPool.h"
#include <memory>
#include <cstdlib>
#include <new>
#include <stdexcept>

namespace { bool g_FailAllocation{}; }
// 指定時に確保を失敗させ、プールの状態を確認する.
void* operator new(std::size_t Size)
{
    if (g_FailAllocation) { throw std::bad_alloc{}; }
    if (void* p{ std::malloc(Size) }) { return p; }
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

int main()
{
    // 再入した取得で容量を使い切った場合、外側は登録しない.
    ReusableSlotPool<int> limited{ 1 };
    int* inner{};
    int* outer{ limited.Acquire([&] {
        inner = limited.Acquire([] { return std::make_unique<int>(1); });
        return std::make_unique<int>(2);
    }) };
    if (!inner || outer || limited.ActiveCount() != 1 || limited.CreatedCount() != 1 || !limited.Owns(inner)) return 1;
    if (!limited.Return(inner) || limited.ActiveCount() != 0 || limited.FreeCount() != 1) return 2;
    // 容量があれば再入した要素と外側の要素を両方登録する.
    ReusableSlotPool<int> room{ 3 };
    int* nested{};
    int* result{ room.Acquire([&] {
        nested = room.Acquire([] { return std::make_unique<int>(3); });
        return std::make_unique<int>(4);
    }) };
    if (!nested || !result || nested == result || room.ActiveCount() != 2 || room.CreatedCount() != 2) return 3;
    try {
        room.Acquire([&]() -> std::unique_ptr<int> { throw std::runtime_error("create"); });
        return 4;
    } catch (const std::runtime_error&) {}
    if (room.ActiveCount() != 2 || room.CreatedCount() != 2 || !room.Owns(nested) || !room.Owns(result)) return 5;
    // 生成後の登録失敗でも、再入して確保した要素を保持する.
    ReusableSlotPool<int> allocation{ 3 };
    int* retained{};
    try {
        allocation.Acquire([&] {
            retained = allocation.Acquire([] { return std::make_unique<int>(5); });
            auto pending{ std::make_unique<int>(6) };
            g_FailAllocation = true;
            return pending;
        });
        return 6;
    } catch (const std::bad_alloc&) { g_FailAllocation = false; }
    if (!retained || allocation.ActiveCount() != 1 || allocation.CreatedCount() != 1 || !allocation.Owns(retained)) return 7;
    if (!allocation.Acquire([] { return std::make_unique<int>(7); }) || allocation.ActiveCount() != 2) return 8;
    return 0;
}
