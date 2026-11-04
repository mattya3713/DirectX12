#include <cstdint>
#include <limits>
#include "99_Utility/Math/Math.h"

int main()
{
    if (MyMath::Clamp(-15, 10) != -10 || MyMath::Clamp(15, 10) != 10 || MyMath::Clamp(3, 10) != 3) { return 1; }
    if (MyMath::Clamp((std::numeric_limits<int>::min)(), (std::numeric_limits<int>::max)()) != -(std::numeric_limits<int>::max)()) { return 2; }
    if (MyMath::Clamp<std::int16_t>(-15, 10) != -10 || MyMath::Clamp<std::int16_t>(15, 10) != 10) { return 3; }
    if (MyMath::Clamp(-15.0f, 10.0f) != -10.0f || MyMath::Clamp(3.0f, 10.0f) != 3.0f) { return 4; }
    return 0;
}
