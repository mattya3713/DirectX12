#include "99_Utility/Math/Random/Random.h"

int main()
{
    const std::vector<int> values{ 10, 20, 30, 40 };
    std::mt19937 expected_engine{ 1234u };
    MyRand::detail::Engine().seed(1234u);
    for (int i{ 0 }; i < 100; ++i)
    {
        std::uniform_int_distribution<> distribution{ 0, static_cast<int>(values.size()) - 1 };
        if (MyRand::GetRandomValue(values) != values[distribution(expected_engine)]) { return 1; }
    }
    if (MyRand::GetRandomValue({}) != 0) { return 2; }
    if (MyRand::detail::Engine() != expected_engine) { return 3; }

    // intの範囲を超える要素数も、配列を確保せず選択範囲を検証する.
    static_assert(sizeof(std::size_t) > sizeof(int));
    const std::size_t large_count = static_cast<std::size_t>((std::numeric_limits<int>::max)()) * 2 + 1;
    std::mt19937 large_expected{ 4321u };
    MyRand::detail::Engine().seed(4321u);
    std::uniform_int_distribution<std::size_t> large_distribution{ 0, large_count - 1 };
    bool selected_above_int_max = false;
    for (int i{ 0 }; i < 100; ++i)
    {
        const std::size_t actual = MyRand::detail::RandomIndex(large_count);
        if (actual != large_distribution(large_expected)) { return 4; }
        if (actual > static_cast<std::size_t>((std::numeric_limits<int>::max)())) { selected_above_int_max = true; }
    }
    if (!selected_above_int_max || MyRand::detail::Engine() != large_expected) { return 5; }
    return 0;
}