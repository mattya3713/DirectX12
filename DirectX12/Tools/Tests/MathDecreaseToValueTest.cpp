// DecreaseToValue の境界・通常入力の単体テスト.
#include <cstdint>
#include <limits>
#include "99_Utility/Math/Math.h"

int main()
{
    constexpr int INT_MIN_V = (std::numeric_limits<int>::min)();
    constexpr int INT_MAX_V = (std::numeric_limits<int>::max)();

    // 通常入力: 両方向の移動とスナップ.
    int v{ 10 };  MyMath::DecreaseToValue(v, 0, 3);  if (v != 7)  return 1;
    v = -10;     MyMath::DecreaseToValue(v, 0, 3);  if (v != -7) return 2;
    v = 2;       MyMath::DecreaseToValue(v, 0, 3);  if (v != 0)  return 3;
    v = -2;      MyMath::DecreaseToValue(v, 0, 3);  if (v != 0)  return 4;
    v = 5;       MyMath::DecreaseToValue(v, 5, 1);  if (v != 5)  return 5;
    v = 10;      MyMath::DecreaseToValue(v, 0, 0);  if (v != 10) return 6;

    // 境界: 符号付きintの極端な差、両方向.
    v = INT_MIN_V; MyMath::DecreaseToValue(v, INT_MAX_V, 1);        if (v != INT_MIN_V + 1) return 7;
    v = INT_MAX_V; MyMath::DecreaseToValue(v, INT_MIN_V, 1);        if (v != INT_MAX_V - 1) return 8;
    v = INT_MIN_V; MyMath::DecreaseToValue(v, INT_MAX_V, INT_MAX_V); if (v != -1)           return 9;
    v = INT_MAX_V; MyMath::DecreaseToValue(v, INT_MIN_V, INT_MAX_V); if (v != 0)            return 10;

    // 境界: int8_t. 明示テンプレート引数で推論の矛盾を避ける.
    std::int8_t s8{ -128 };
    MyMath::DecreaseToValue<std::int8_t>(s8, 127, 1);    if (s8 != -127) return 11;
    s8 = -128; MyMath::DecreaseToValue<std::int8_t>(s8, 127, 127);  if (s8 != -1)  return 12;
    s8 = 127;  MyMath::DecreaseToValue<std::int8_t>(s8, -128, 127); if (s8 != 0)   return 13;
    s8 = -120; MyMath::DecreaseToValue<std::int8_t>(s8, 127, 127);  if (s8 != 7)   return 14;
    s8 = 5;    MyMath::DecreaseToValue<std::int8_t>(s8, 0, 10);     if (s8 != 0)   return 15;

    // 境界: int16_t.
    std::int16_t s16{ -32768 };
    MyMath::DecreaseToValue<std::int16_t>(s16, 32767, 1);     if (s16 != -32767) return 16;
    s16 = -32768; MyMath::DecreaseToValue<std::int16_t>(s16, 32767, 32767); if (s16 != -1) return 17;
    s16 = 32767;  MyMath::DecreaseToValue<std::int16_t>(s16, -32768, 32767); if (s16 != 0)  return 18;

    // 境界: int64_t.
    std::int64_t s64{ (std::numeric_limits<std::int64_t>::min)() };
    MyMath::DecreaseToValue<std::int64_t>(s64, (std::numeric_limits<std::int64_t>::max)(), 5);
    if (s64 != (std::numeric_limits<std::int64_t>::min)() + 5) return 19;
    s64 = (std::numeric_limits<std::int64_t>::max)();
    MyMath::DecreaseToValue<std::int64_t>(s64, (std::numeric_limits<std::int64_t>::min)(), 5);
    if (s64 != (std::numeric_limits<std::int64_t>::max)() - 5) return 20;

    // 負のAmount: 目標へスナップせず離れる（旧挙動と同じ）.
    v = 10;  MyMath::DecreaseToValue(v, 0, -3); if (v != 13)  return 21;
    v = -10; MyMath::DecreaseToValue(v, 0, -3); if (v != -13) return 22;
    v = 5;   MyMath::DecreaseToValue(v, 5, -3); if (v != 8)   return 23;

    // 浮動小数点: 従来どおり.
    float f{ 10.0f }; MyMath::DecreaseToValue(f, 0.0f, 3.0f); if (f != 7.0f) return 24;
    f = 1.5f;        MyMath::DecreaseToValue(f, 0.0f, 3.0f); if (f != 0.0f) return 25;

    // 符号なし: 昇格で差がintになる型の旧挙動（正しくスナップ）を維持.
    unsigned char uc{ 0 };   MyMath::DecreaseToValue<unsigned char>(uc, 5, 10);  if (uc != 5)  return 26;
    uc = 20;                MyMath::DecreaseToValue<unsigned char>(uc, 5, 3);   if (uc != 17) return 27;
    uc = 200;               MyMath::DecreaseToValue<unsigned char>(uc, 5, 250); if (uc != 5)  return 28;
    unsigned short us{ 0 };  MyMath::DecreaseToValue<unsigned short>(us, 5, 10); if (us != 5)  return 29;
    us = 20;                MyMath::DecreaseToValue<unsigned short>(us, 5, 3);  if (us != 17) return 30;

    return 0;
}
