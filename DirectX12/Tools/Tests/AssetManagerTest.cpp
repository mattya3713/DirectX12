#include "99_Utility/Asset/AssetManager.h"
#include <filesystem>
#include <memory>
#include <stdexcept>

int main()
{
    AssetManager<int> manager{};
    int calls{};
    auto loader = [&calls](const std::filesystem::path&) { ++calls; return std::make_shared<int>(42); };
    auto first{ manager.Load("dir/./sub/../sub/asset.txt", loader) };
    auto shared{ manager.Load("dir/sub/asset.txt", loader) };
    if (!first || *first != 42 || shared != first || calls != 1 || manager.GetSize() != 1) return 1;
    manager.Unload("dir/sub/asset.txt");
    if (manager.GetSize() != 0 || manager.Find("dir/sub/asset.txt") || *first != 42 || shared != first) return 2;
    auto reloaded{ manager.Load("dir/sub/asset.txt", loader) };
    if (!reloaded || reloaded == first || calls != 2) return 3;
    std::weak_ptr<int> observed{ reloaded };
    reloaded.reset();
    if (!observed.expired() || manager.GetSize() != 1 || manager.Find("dir/sub/asset.txt") || manager.GetSize() != 0) return 4;
    auto alive{ std::make_shared<int>(7) };
    auto expired{ std::make_shared<int>(8) };
    manager.Register("alive", alive);
    manager.Register("expired", expired);
    expired.reset();
    manager.ClearExpired();
    if (manager.GetSize() != 1 || manager.Find("alive") != alive) return 5;
    if (manager.Load("empty", {}) || manager.GetSize() != 1) return 6;
    try {
        manager.Load("throw", [](const std::filesystem::path&) -> std::shared_ptr<int> { throw std::runtime_error("load"); });
        return 7;
    } catch (const std::runtime_error&) {}
    if (manager.GetSize() != 1) return 8;
    auto recovered{ manager.Load("throw", loader) };
    if (!recovered || *recovered != 42 || calls != 3 || manager.Find("throw") != recovered) return 9;
    return 0;
}
