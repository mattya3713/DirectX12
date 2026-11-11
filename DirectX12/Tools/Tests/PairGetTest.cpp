#include "99_Utility/CustomSTL/pair/Pair.h"

#include <memory>

struct CopyOnly final
{
    explicit CopyOnly(int Value) : value{ Value } {}
    CopyOnly(const CopyOnly&) = default;
    CopyOnly(CopyOnly&&) = delete;
    int value;
};

int main()
{
    MyPair::pair<int, double> value{ 3, 2.5 };
    if (value.get<0>() != 3 || value.get<1>() != 2.5) { return 1; }
    if (std::get<0>(value) != 3 || std::get<1>(value) != 2.5) { return 3; }
    const auto& read_only = value;
    if (read_only.get<0>() != 3 || read_only.get<1>() != 2.5) { return 2; }
    MyPair::pair<std::unique_ptr<int>, int> owned{ std::make_unique<int>(7), 9 };
    if (!owned.get<0>() || *owned.get<0>() != 7 || owned.get<1>() != 9) { return 4; }
    int original{ 5 };
    MyPair::pair<int&, int> reference{ original, 2 };
    reference.get<0>() = 8;
    if (original != 8) { return 5; }
    CopyOnly input{ 11 };
    MyPair::pair<CopyOnly, int> copied{ input, 3 };
    if (copied.get<0>().value != 11) { return 6; }

    auto& [first, second] = value;
    first = 17;
    if (value.get<0>() != 17 || second != 2.5) { return 7; }
    const auto& [alias, number] = reference;
    alias = 13;
    if (original != 13 || number != 2) { return 8; }

    auto [moved, tag] = std::move(owned);
    if (!moved || *moved != 7 || tag != 9 || owned.get<0>()) { return 9; }
    return 0;
}
