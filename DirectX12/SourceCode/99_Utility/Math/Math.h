/****************************
*	痒い所に手を届かせる系の計算.h.
*   担当:淵脇 未来
****/
#pragma once
#include <algorithm>
#include <cmath>

namespace MyMath {
    /**********************************************************
    * @brief     : 値を範囲に収める.
    * @param[in] : Value 対象の値.
    * @param[in] : Min   下限.
    * @param[in] : Max   上限.
    * @return    : T    範囲内に収めた値.
    **********************************************************/
    template <typename T>
    T Clamp(const T& Value, const T& Min, const T& Max);

    /**********************************************************
    * @brief     : 値を絶対値の範囲に収める.
    * @param[in] : Value  対象の値.
    * @param[in] : MaxAbs 絶対値の上限(0以上).
    * @return    : T      範囲内に収めた値.
    **********************************************************/
    template <typename T>
    T Clamp(const T& Value, const T& MaxAbs);

    /**********************************************************
    * @brief        : 値を目標へ近づける.
    * @param[in,out]: Value  更新する値.
    * @param[in]    : Median 目標値.
    * @param[in]    : Amount 変化量.
    **********************************************************/
    template<typename T>
    void DecreaseToValue(T& Value, T Median, T Amount);
}

#include "Math.inl" // インライン実装を含むファイルをインクルード.