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

    // 全31種: 時間と所要時間を同倍率にしても結果が一致すること.
    constexpr float SCALE_EPSILON{ 0.001f };
    constexpr float SCALE_FACTORS[]{ 0.25f, 0.5f, 3.0f, 4.0f, 100.0f };
    constexpr float SCALE_SAMPLE_TIMES[]{ 0.0f, 0.137f, 0.25f, 0.5f, 0.7f, 1.0f };
    for (int index{ 0 }; index <= static_cast<int>(MyEasing::Type::InOutBounce); ++index)
    {
        const auto type{ static_cast<MyEasing::Type>(index) };
        for (const float baseTime : SCALE_SAMPLE_TIMES)
        {
            float expected{};
            MyEasing::UpdateEasing(type, baseTime, 1.0f, START, END, expected);
            for (const float scale : SCALE_FACTORS)
            {
                float scaled{};
                MyEasing::UpdateEasing(type, baseTime * scale, 1.0f * scale, START, END, scaled);
                if (!std::isfinite(expected) || !std::isfinite(scaled) ||
                    std::fabs(expected - scaled) > SCALE_EPSILON)
                {
                    std::printf("failed scale: %s time=%.5f scale=%.5f expected=%.5f scaled=%.5f\n",
                        MyEasing::GetEasingTypeName(type), static_cast<double>(baseTime),
                        static_cast<double>(scale), static_cast<double>(expected),
                        static_cast<double>(scaled));
                    return 3;
                }
            }
        }
    }

    // 全31種: 開始・終了を逆転した値で正常に補間できること.
    constexpr float REVERSE_EPSILON{ 0.001f };
    constexpr float REVERSE_SAMPLE_TIMES[]{ 0.0f, 0.125f, 0.3f, 0.5f, 0.625f, 0.9f, 1.0f };
    for (int index{ 0 }; index <= static_cast<int>(MyEasing::Type::InOutBounce); ++index)
    {
        const auto type{ static_cast<MyEasing::Type>(index) };

        // 逆転でも端点が開始値・終了値に一致すること.
        float reversed_start{};
        float reversed_end{};
        MyEasing::UpdateEasing(type, 0.0f, 1.0f, END, START, reversed_start);
        MyEasing::UpdateEasing(type, 1.0f, 1.0f, END, START, reversed_end);
        if (!std::isfinite(reversed_start) || !std::isfinite(reversed_end) ||
            std::fabs(reversed_start - END) > EPSILON || std::fabs(reversed_end - START) > EPSILON)
        {
            std::printf("failed reverse endpoints: %s start=%.5f end=%.5f\n",
                MyEasing::GetEasingTypeName(type), static_cast<double>(reversed_start),
                static_cast<double>(reversed_end));
            return 4;
        }

        for (const float time : REVERSE_SAMPLE_TIMES)
        {
            float normal{};
            float reversed{};
            MyEasing::UpdateEasing(type, time, 1.0f, START, END, normal);
            MyEasing::UpdateEasing(type, time, 1.0f, END, START, reversed);
            if (!std::isfinite(normal) || !std::isfinite(reversed) ||
                // 逆転は全イージングがStart + (End - Start) * f(t) の形なので通常側と対称になること.
                std::fabs(reversed - (START + END - normal)) > REVERSE_EPSILON)
            {
                std::printf("failed reverse: %s time=%.5f normal=%.5f reversed=%.5f\n",
                    MyEasing::GetEasingTypeName(type), static_cast<double>(time),
                    static_cast<double>(normal), static_cast<double>(reversed));
                return 4;
            }
        }
    }

    // 未知のTypeがStartを返すこと.
    {
        constexpr int UNKNOWN_TYPES[]{ 31 };
        for (const int rawType : UNKNOWN_TYPES)
        {
            const auto type{ static_cast<MyEasing::Type>(rawType) };
            float middle{};
            float start{};
            float end{};
            MyEasing::UpdateEasing(type, 0.5f, 1.0f, START, END, middle);
            MyEasing::UpdateEasing(type, 0.0f, 1.0f, START, END, start);
            MyEasing::UpdateEasing(type, 3.0f, 1.0f, START, END, end);
            if (middle != START || start != START || end != START)
            {
                std::printf("failed unknown type: %d middle=%.5f start=%.5f end=%.5f\n",
                    rawType, static_cast<double>(middle), static_cast<double>(start),
                    static_cast<double>(end));
                return 5;
            }
        }
    }
    return 0;
}
