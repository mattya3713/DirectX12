#include "99_Utility/ECS/World.h"
#include <stdexcept>

namespace {
struct CopySafe {
    int value{};
    explicit CopySafe(int Value) : value{ Value } {}
    CopySafe(const CopySafe&) = default;
    CopySafe(CopySafe&&) = default;
    CopySafe& operator=(const CopySafe&) noexcept = default;
    CopySafe& operator=(CopySafe&& Other) { value = Other.value; Other.value = -1; throw std::runtime_error("move"); }
};
struct MoveSafe {
    int value{};
    int* moves{};
    explicit MoveSafe(int Value, int* pMoves) : value{ Value }, moves{ pMoves } {}
    MoveSafe(const MoveSafe&) = default;
    MoveSafe(MoveSafe&&) = default;
    MoveSafe& operator=(const MoveSafe&) noexcept = default;
    MoveSafe& operator=(MoveSafe&& Other) noexcept { value = Other.value; moves = Other.moves; ++*moves; return *this; }
};
}
int main() {
    ECS::World world{};
    const auto first{ world.CreateEntity() };
    const auto survivor{ world.CreateEntity() };
    world.AddComponent<CopySafe>(first, 1);
    world.AddComponent<CopySafe>(survivor, 2);
    if (!world.DestroyEntity(first)) return 1;
    world.FlushDestroyed();
    if (world.IsAlive(first) || !world.IsAlive(survivor)) return 2;
    const auto* value{ world.GetComponent<CopySafe>(survivor) };
    if (!value || value->value != 2) return 3;
    ECS::ComponentStorage<MoveSafe> storage{};
    int moves{};
    const ECS::Entity a{ 0, 1 }, b{ 1, 1 };
    storage.Add(a, MoveSafe{ 3, &moves });
    storage.Add(b, MoveSafe{ 4, &moves });
    if (!storage.Remove(a) || moves != 1 || !storage.TryGet(b) || storage.TryGet(b)->value != 4) return 4;
    return 0;
}
