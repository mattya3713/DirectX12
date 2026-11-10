/****************************
* イージング関数をまとめた系.h.
* 担当:淵脇 未来
****/
#pragma once

#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace MyEasing {
    //-----------------
    // https://easings.net/ja
    // チートシート.
    // Circ系はTime / MaxTimeが[0, 1]を外れると非数になり得る.

    enum class Type
    {
        Liner,
        InSine,
        OutSine,
        InOutSine,
        InQuad,
        OutQuad,
        InOutQuad,
        InCubic,
        OutCubic,
        InOutCubic,
        InQuart,
        OutQuart,
        InOutQuart,
        InQuint,
        OutQuint,
        InOutQuint,
        InExpo,
        OutExpo,
        InOutExpo,
        InCirc,
        OutCirc,
        InOutCirc,
        InBack,
        OutBack,
        InOutBack,
        InElastic,
        OutElastic,
        InOutElastic,
        InBounce,
        OutBounce,
        InOutBounce

    };

    /**********************************************************
    * @brief     : 対応したEasing関数を実行.
    * @param[in] : Type    イージングの種類.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void UpdateEasing(Type Type, float Time, float MaxTime, T Start, T End, T& Out);
    // イージング名を取得する.
    inline const char* GetEasingTypeName(MyEasing::Type EasingType) noexcept;

    /**********************************************************
    * @brief     : 等速で補間.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void Liner(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 正弦で加速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InSine(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 正弦で減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutSine(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 正弦で加減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutSine(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 2乗で加速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InQuad(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 2乗で減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutQuad(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 2乗で加減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutQuad(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 3乗で加速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InCubic(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 3乗で減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutCubic(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 3乗で加減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutCubic(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 4乗で加速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InQuart(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 4乗で減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutQuart(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 4乗で加減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutQuart(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 5乗で加速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InQuint(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 5乗で減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutQuint(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 5乗で加減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutQuint(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 指数関数で加速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InExpo(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 指数関数で減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutExpo(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 指数関数で加減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutExpo(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 円弧で加速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InCirc(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 円弧で減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutCirc(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 円弧で加減速.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutCirc(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 始点を越えてから進む.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InBack(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 終点を越えてから戻る.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutBack(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 両端を越えてから戻る.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutBack(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 始点で振動してから進む.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InElastic(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 終点で振動してから止まる.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutElastic(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 両端で振動する.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutElastic(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 始点で跳ねてから進む.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InBounce(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 終点で跳ねてから止まる.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutBounce(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 両端で跳ねる.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutBounce(float Time, float MaxTime, T Start, T End, T& Out);

}
#include "Easing.inl"
