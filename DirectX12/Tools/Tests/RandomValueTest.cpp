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
    return MyRand::detail::Engine() == expected_engine ? 0 : 3;
}