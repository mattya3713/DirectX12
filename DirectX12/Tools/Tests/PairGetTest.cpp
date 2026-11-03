#include "99_Utility/CustomSTL/pair/Pair.h"

int main()
{
    MyPair::pair<int, double> value{ 3, 2.5 };
    if (value.get<0>() != 3 || value.get<1>() != 2.5) { return 1; }
    if (std::get<0>(value) != 3 || std::get<1>(value) != 2.5) { return 3; }
    const auto& read_only = value;
    return read_only.get<0>() == 3 && read_only.get<1>() == 2.5 ? 0 : 2;
}