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
            // 符号付きの極端な差でもオーバーフローしないよう、符号なしに変換してから減算する.
            // 小さい型は整数昇格で減算がintに変わるため、結果もUnsignedTへ明示変換して比較する.
            // 負の変化量は目標から離す旧挙動のまま扱う.
            const bool bCanSnap = Amount >= static_cast<T>(0);
            if (Value >= Median)
            {
                if (bCanSnap && static_cast<UnsignedT>(static_cast<UnsignedT>(Value) - static_cast<UnsignedT>(Median)) <= static_cast<UnsignedT>(Amount))
                {
                    Value = Median;
                    return;
                }
                Value -= Amount;
            }
            else
            {
                if (bCanSnap && static_cast<UnsignedT>(static_cast<UnsignedT>(Median) - static_cast<UnsignedT>(Value)) <= static_cast<UnsignedT>(Amount))
                {
                    Value = Median;
                    return;
                }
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