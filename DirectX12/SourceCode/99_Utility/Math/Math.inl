#pragma once
#include "Math.h"
#include <type_traits>

namespace MyMath {
    //-----------------
    // クランプ : 値を範囲に収める.

    // 通常クランプ.
    template <typename T>
    inline T Clamp(const T& Value, const T& Min, const T& Max) {
        return std::max(Min, std::min(Value, Max));
    }

    // 絶対値クランプ.
    template <typename T>
    inline T Clamp(const T& Value, const T& MaxAbs) {
        if constexpr (std::is_integral_v<T> && std::is_signed_v<T>) {
            return std::max(static_cast<T>(-MaxAbs), std::min(Value, MaxAbs));
        }
        else {
            return std::max(MaxAbs * -1.f, std::min(Value, MaxAbs));
        }
    }

    //-----------------
    // 値を減少(増加)させる.
    template<typename T>
    inline void DecreaseToValue(T& Value, T Median, T Amount)
    {
        if constexpr (std::is_integral_v<T> && std::is_signed_v<T>)
        {
            using UnsignedT = std::make_unsigned_t<T>;
            const bool decreasing = Value >= Median;
            // 非負の変化量が目標に届くか、符号なしの差で調べる.
            if (Amount >= 0)
            {
                const auto upper = static_cast<UnsignedT>(decreasing ? Value : Median);
                const auto lower = static_cast<UnsignedT>(decreasing ? Median : Value);
                // 小さい整数型は減算時に昇格するので元の幅に戻す.
                const auto distance = static_cast<UnsignedT>(upper - lower);
                if (distance <= static_cast<UnsignedT>(Amount))
                {
                    Value = Median;
                    return;
                }
            }

            if (decreasing)
            {
                Value -= Amount;
            }
            else
            {
                Value += Amount;
            }
        }
        else
        {
            if (std::abs(Value - Median) <= Amount)
            {
                Value = Median;
                return;
            }

            if (Value >= Median)
            {
                Value -= Amount;
            }
            else
            {
                Value += Amount;
            }
        }
    }
}