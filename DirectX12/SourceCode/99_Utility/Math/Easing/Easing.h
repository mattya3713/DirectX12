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
    inline const char* GetEasingTypeName(MyEasing::Type type);

    /**********************************************************
    * @brief     : 等速直線運動.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void Liner(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初はゆっくり、後半は速く加速する.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InSine(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初は速く、徐々に減速し終わりがゆっくりになる.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutSine(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 始めと終わりがゆっくりで、中間が速い動き.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutSine(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 加速しながら動く、最初は遅く後半で急激に速くなる.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InQuad(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初は速く、後半で急激に減速する.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutQuad(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初と最後でゆっくりし、中間で急速に動く.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutQuad(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初は非常にゆっくり、後半で急速に動く.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InCubic(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初に急速に動き、後半はゆっくり減速する.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutCubic(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 始めと終わりはゆっくりで、中間は急速に動く.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutCubic(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 徐々に加速し、終わり際に急速に動く.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InQuart(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初に急速に動き、後半は徐々に減速する.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutQuart(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初と最後がゆっくりで、中間が非常に速くなる.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutQuart(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初は非常にゆっくり、後半で急激に加速する.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InQuint(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初に急激に動き、後半は非常にゆっくりになる.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutQuint(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 始めと終わりはゆっくりで、中間は急激に動く.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutQuint(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初はほとんど動かず、後半で急速に動き始める.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InExpo(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初に急速に動き、後半は急激に減速する.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutExpo(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 始めと終わりがゆっくりで、中間は急激に動く.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutExpo(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 円弧に沿って加速する.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InCirc(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初に急速に動き、後半でゆっくり動く.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutCirc(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 円弧に沿って加速し、後半で減速する.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutCirc(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 始点から一度逆へ動いて加速する.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InBack(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 終点を一度通り過ぎて戻る.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutBack(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 始点から逆へ動き、終点を通り過ぎて戻る.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InOutBack(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 振幅を増やしながら振動して進む.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void InElastic(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 最初は急速に動き、後半で弾むような動きになる.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutElastic(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 振動しながら進み、終点で収まる.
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
    * @brief     : 最初に急速に動き、後半で跳ねるような動きになる.
    * @param[in] : Time    経過時間.
    * @param[in] : MaxTime 所要時間. 0以外でTimeと同じ単位.
    * @param[in] : Start   開始値.
    * @param[in] : End     終了値.
    * @param[out]: Out     計算結果.
    **********************************************************/
    template<typename T>
    inline void OutBounce(float Time, float MaxTime, T Start, T End, T& Out);

    /**********************************************************
    * @brief     : 始点と終点で跳ねる.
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
