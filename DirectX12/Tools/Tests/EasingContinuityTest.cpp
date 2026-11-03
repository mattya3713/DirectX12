#include "99_Utility/Math/Easing/Easing.h"

#include <cmath>
#include <cstdio>

int main()
{
    constexpr float START{ 2.0f };
    constexpr float END{ 10.0f };
    constexpr float EPSILON{ 0.02f };
    for (int index{ 0 }; index <= static_cast<int>(MyEasing::Type::InOutBounce); ++index)
    {
        const auto type{ static_cast<MyEasing::Type>(index) };
        float start{};
        float before_middle{};
        float middle{};
        float after_middle{};
        float before_end{};
        float end{};
        MyEasing::UpdateEasing(type, 0.0f, 1.0f, START, END, start);
        MyEasing::UpdateEasing(type, 0.4999999f, 1.0f, START, END, before_middle);
        MyEasing::UpdateEasing(type, 0.5f, 1.0f, START, END, middle);
        MyEasing::UpdateEasing(type, 0.5000001f, 1.0f, START, END, after_middle);
        MyEasing::UpdateEasing(type, 0.9999999f, 1.0f, START, END, before_end);
        MyEasing::UpdateEasing(type, 1.0f, 1.0f, START, END, end);
        if (!std::isfinite(start) || !std::isfinite(before_middle) || !std::isfinite(middle) ||
            !std::isfinite(after_middle) || !std::isfinite(before_end) || !std::isfinite(end) ||
            std::fabs(start - START) > EPSILON || std::fabs(end - END) > EPSILON ||
            std::fabs(before_middle - after_middle) > EPSILON || std::fabs(before_end - end) > EPSILON ||
            std::fabs(middle - before_middle) > EPSILON)
        {
            std::printf("failed: %s start=%.5f midpoint=%.5f/%.5f end=%.5f/%.5f\n",
                MyEasing::GetEasingTypeName(type), static_cast<double>(start),
                static_cast<double>(before_middle), static_cast<double>(after_middle),
                static_cast<double>(before_end), static_cast<double>(end));
            return 1;
        }
    }
    for (int i{ 0 }; i <= 10; ++i)
    {
        const float time{ static_cast<float>(i) / 10.0f };
        float in{};
        float out{};
        MyEasing::InBounce(time, 1.0f, START, END, in);
        MyEasing::OutBounce(1.0f - time, 1.0f, START, END, out);
        if (std::fabs(in + out - START - END) > EPSILON) { return 2; }
    }
    return 0;
}
