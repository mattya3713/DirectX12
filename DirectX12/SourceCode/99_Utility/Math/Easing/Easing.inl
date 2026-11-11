#pragma once

#include "Easing.h"

#include <numbers>

namespace MyEasing {

    // float演算に使う円周率.
    constexpr float PI_F = std::numbers::pi_v<float>;

    // 種類に応じて補間.
    template<typename T>
    void UpdateEasing(Type Type, float Time, float MaxTime, T Start, T End, T& Out)
    {
        switch (Type)
        {
            case MyEasing::Type::Liner:         Liner(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InSine:        InSine(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::OutSine:       OutSine(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InOutSine:     InOutSine(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InQuad:        InQuad(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::OutQuad:       OutQuad(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InOutQuad:     InOutQuad(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InCubic:       InCubic(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::OutCubic:      OutCubic(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InOutCubic:    InOutCubic(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InQuart:       InQuart(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::OutQuart:      OutQuart(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InOutQuart:    InOutQuart(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InQuint:       InQuint(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::OutQuint:      OutQuint(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InOutQuint:    InOutQuint(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InExpo:        InExpo(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::OutExpo:       OutExpo(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InOutExpo:     InOutExpo(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InCirc:        InCirc(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::OutCirc:       OutCirc(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InOutCirc:     InOutCirc(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InBack:        InBack(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::OutBack:       OutBack(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InOutBack:     InOutBack(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InElastic:     InElastic(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::OutElastic:    OutElastic(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InOutElastic:  InOutElastic(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InBounce:      InBounce(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::OutBounce:     OutBounce(Time, MaxTime, Start, End, Out); break;
            case MyEasing::Type::InOutBounce:   InOutBounce(Time, MaxTime, Start, End, Out); break;
            default:                              Out = Start; // 例外は動かさない.
        }
    }

    // イージング名を取得.
    const char* GetEasingTypeName(MyEasing::Type EasingType) noexcept
    {
        switch (EasingType)
        {
        case MyEasing::Type::Liner:         return "Liner";
        case MyEasing::Type::InSine:        return "InSine";
        case MyEasing::Type::OutSine:       return "OutSine";
        case MyEasing::Type::InOutSine:     return "InOutSine";
        case MyEasing::Type::InQuad:        return "InQuad";
        case MyEasing::Type::OutQuad:       return "OutQuad";
        case MyEasing::Type::InOutQuad:     return "InOutQuad";
        case MyEasing::Type::InCubic:       return "InCubic";
        case MyEasing::Type::OutCubic:      return "OutCubic";
        case MyEasing::Type::InOutCubic:    return "InOutCubic";
        case MyEasing::Type::InQuart:       return "InQuart";
        case MyEasing::Type::OutQuart:      return "OutQuart";
        case MyEasing::Type::InOutQuart:    return "InOutQuart";
        case MyEasing::Type::InQuint:       return "InQuint";
        case MyEasing::Type::OutQuint:      return "OutQuint";
        case MyEasing::Type::InOutQuint:    return "InOutQuint";
        case MyEasing::Type::InExpo:        return "InExpo";
        case MyEasing::Type::OutExpo:       return "OutExpo";
        case MyEasing::Type::InOutExpo:     return "InOutExpo";
        case MyEasing::Type::InCirc:        return "InCirc";
        case MyEasing::Type::OutCirc:       return "OutCirc";
        case MyEasing::Type::InOutCirc:     return "InOutCirc";
        case MyEasing::Type::InBack:        return "InBack";
        case MyEasing::Type::OutBack:       return "OutBack";
        case MyEasing::Type::InOutBack:     return "InOutBack";
        case MyEasing::Type::InElastic:     return "InElastic";
        case MyEasing::Type::OutElastic:    return "OutElastic";
        case MyEasing::Type::InOutElastic:  return "InOutElastic";
        case MyEasing::Type::InBounce:      return "InBounce";
        case MyEasing::Type::OutBounce:     return "OutBounce";
        case MyEasing::Type::InOutBounce:   return "InOutBounce";
        default:                            return "Unknown";
        }
    }

    // 等速で補間.
    template<typename T>
    void Liner(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * t;
    }

    // 正弦で加速.
    template<typename T>
    void InSine(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * (1 - std::cos(t * (PI_F * 0.5f)));
    }

    // 正弦で減速.
    template<typename T>
    void OutSine(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * std::sin(t * (PI_F * 0.5f));
    }

    // 正弦で加減速.
    template<typename T>
    void InOutSine(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * (-(std::cos(PI_F * t) - 1) * 0.5f);
    }

    // 2乗で加速.
    template<typename T>
    void InQuad(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * t * t;
    }

    // 2乗で減速.
    template<typename T>
    void OutQuad(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * t * (2 - t);
    }

    // 2乗で加減速.
    template<typename T>
    void InOutQuad(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        if (t < 0.5f) { Out = Start + (End - Start) * 2 * t * t; return; }
        Out = Start + (End - Start) * (-1 + (4 - 2 * t) * t);
    }

    // 3乗で加速.
    template<typename T>
    void InCubic(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * t * t * t;
    }

    // 3乗で減速.
    template<typename T>
    void OutCubic(float Time, float MaxTime, T Start, T End, T& Out)
    {
        float t{ Time / MaxTime };
        t--;
        Out = Start + (End - Start) * (t * t * t + 1);
    }

    // 3乗で加減速.
    template<typename T>
    void InOutCubic(float Time, float MaxTime, T Start, T End, T& Out)
    {
        float t{ Time / MaxTime };
        if (t < 0.5f) { Out = Start + (End - Start) * 4 * t * t * t; return; }
        t -= 1;
        Out = Start + (End - Start) * (t * t * t * 4 + 1);
    }

    // 4乗で加速.
    template<typename T>
    void InQuart(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * t * t * t * t;
    }

    // 4乗で減速.
    template<typename T>
    void OutQuart(float Time, float MaxTime, T Start, T End, T& Out)
    {
        float t{ Time / MaxTime };
        t--;
        Out = Start + (End - Start) * (1 - t * t * t * t);
    }

    // 4乗で加減速.
    template<typename T>
    void InOutQuart(float Time, float MaxTime, T Start, T End, T& Out)
    {
        float t{ Time / MaxTime };
        if (t < 0.5f) { Out = Start + (End - Start) * 8 * t * t * t * t; return; }
        t -= 1;
        Out = Start + (End - Start) * (1 - 8 * t * t * t * t);
    }

    // 5乗で加速.
    template<typename T>
    void InQuint(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * t * t * t * t * t;
    }

    // 5乗で減速.
    template<typename T>
    void OutQuint(float Time, float MaxTime, T Start, T End, T& Out)
    {
        float t{ Time / MaxTime };
        t--;
        Out = Start + (End - Start) * (t * t * t * t * t + 1);
    }

    // 5乗で加減速.
    template<typename T>
    void InOutQuint(float Time, float MaxTime, T Start, T End, T& Out)
    {
        float t{ Time / MaxTime };
        if (t < 0.5f) { Out = Start + (End - Start) * 16 * t * t * t * t * t; return; }
        t -= 1;
        Out = Start + (End - Start) * (t * t * t * t * t * 16 + 1);
    }

    // 指数関数で加速.
    template<typename T>
    void InExpo(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * (t == 0 ? 0 : std::pow(2.0f, 10 * (t - 1)));
    }

    // 指数関数で減速.
    template<typename T>
    void OutExpo(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * (t == 1 ? 1 : 1 - std::pow(2.0f, -10 * t));
    }

    // 指数関数で加減速.
    template<typename T>
    void InOutExpo(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        if (t == 0) { Out = Start; return; }
        if (t == 1) { Out = End; return; }
        if (t < 0.5f) { Out = Start + (End - Start) * 0.5f * std::pow(2.0f, 10 * (2 * t - 1)); return; }
        Out = Start + (End - Start) * 0.5f * (2 - std::pow(2.0f, -10 * (2 * t - 1)));
    }

    // 円弧で加速.
    template<typename T>
    void InCirc(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * (1 - std::sqrt(1 - t * t));
    }

    // 円弧で減速.
    template<typename T>
    void OutCirc(float Time, float MaxTime, T Start, T End, T& Out)
    {
        float t{ Time / MaxTime };
        t--;
        Out = Start + (End - Start) * std::sqrt(1 - t * t);
    }

    // 円弧で加減速.
    template<typename T>
    void InOutCirc(float Time, float MaxTime, T Start, T End, T& Out)
    {
        float t{ Time / MaxTime };
        if (t < 0.5f) { Out = Start + (End - Start) * 0.5f * (1 - std::sqrt(1 - 4 * t * t)); return; }
        t = t * 2 - 2;
        Out = Start + (End - Start) * 0.5f * (std::sqrt(1 - t * t) + 1);
    }

    // 始点を越えてから進む.
    template<typename T>
    void InBack(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float s{ 1.70158f };
        const float t{ Time / MaxTime };
        Out = Start + (End - Start) * t * t * ((s + 1) * t - s);
    }

    // 終点を越えてから戻る.
    template<typename T>
    void OutBack(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float s{ 1.70158f };
        float t{ Time / MaxTime };
        t--;
        Out = Start + (End - Start) * (t * t * ((s + 1) * t + s) + 1);
    }

    // 両端を越えてから戻る.
    template<typename T>
    void InOutBack(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float s{ 1.70158f * 1.525f };
        float t{ Time / MaxTime };
        if (t < 0.5f) {
            t *= 2;
            Out = Start + (End - Start) * 0.5f * (t * t * ((s + 1) * t - s));
            return;
        }
        t = 2 * t - 2;
        Out = Start + (End - Start) * 0.5f * (t * t * ((s + 1) * t + s) + 2);
    }

    // 始点で振動してから進む.
    template<typename T>
    void InElastic(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        if (t == 0) { Out = Start; return; }
        if (t == 1) { Out = End; return; }
        Out = Start - (End - Start) * std::pow(2.0f, 10 * (t - 1)) * std::sin((t - 1.1f) * 5 * PI_F);
    }

    // 終点で振動してから止まる.
    template<typename T>
    void OutElastic(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const float t{ Time / MaxTime };
        if (t == 0) { Out = Start; return; }
        if (t == 1) { Out = End; return; }
        Out = Start + (End - Start) * std::pow(2.0f, -10 * t) * std::sin((t - 0.1f) * 5 * PI_F) + (End - Start);
    }

    // 両端で振動する.
    template<typename T>
    void InOutElastic(float Time, float MaxTime, T Start, T End, T& Out)
    {
        float t{ Time / MaxTime };
        if (t == 0) { Out = Start; return; }
        if (t == 1) { Out = End; return; }
        if (t < 0.5f) {
            t *= 2;
            Out = Start - (End - Start) * 0.5f * std::pow(2.0f, 10 * (t - 1)) * std::sin((t - 1.1f) * 5 * PI_F);
        }
        else
        {
            t = t * 2 - 1;
            Out = Start + (End - Start) * (0.5f * std::pow(2.0f, -10 * t) * std::sin((t - 0.1f) * 5 * PI_F) + 1.0f);
        }
    }

    // 始点で跳ねてから進む.
    template<typename T>
    void InBounce(float Time, float MaxTime, T Start, T End, T& Out)
    {
        T Emp{};
        OutBounce(MaxTime - Time, MaxTime, Start, End, Emp);
        Out = Start + End - Emp;
    }

    // 終点で跳ねてから止まる.
    template<typename T>
    void OutBounce(float Time, float MaxTime, T Start, T End, T& Out)
    {
        float t{ Time / MaxTime };
        if (t < 1 / 2.75f) {
            Out = Start + (End - Start) * (7.5625f * t * t);
        }
        else if (t < 2 / 2.75f) {
            t -= 1.5f / 2.75f;
            Out = Start + (End - Start) * (7.5625f * t * t + 0.75f);
        }
        else if (t < 2.5f / 2.75f) {
            t -= 2.25f / 2.75f;
            Out = Start + (End - Start) * (7.5625f * t * t + 0.9375f);
        }
        else {
            t -= 2.625f / 2.75f;
            Out = Start + (End - Start) * (7.5625f * t * t + 0.984375f);
        }
    }

    // 両端で跳ねる.
    template<typename T>
    void InOutBounce(float Time, float MaxTime, T Start, T End, T& Out)
    {
        const T middle{ Start + (End - Start) * 0.5f };
        if (Time < MaxTime * 0.5f) {
            InBounce(Time * 2, MaxTime, Start, middle, Out);
        }
        else {
            OutBounce(Time * 2 - MaxTime, MaxTime, middle, End, Out);
        }
    }
}
