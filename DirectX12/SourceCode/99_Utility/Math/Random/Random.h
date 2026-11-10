#pragma once
#include <cstddef>
#include <limits>
#include <random>
#include <vector>

namespace MyRand
{
    namespace detail
    {
        // 乱数エンジンはプログラム全体で1つを使い回す(inline関数のstaticのため複数TUでも共有).
        inline std::mt19937& Engine()
        {
            static std::mt19937 engine{ std::random_device{}() };
            return engine;
        }

        // 空でない配列のインデックスを選ぶ.
        inline std::size_t RandomIndex(std::size_t Count)
        {
            // 前提: Count > 0. 空配列の判定は呼び出し側で行う.
            if (Count <= static_cast<std::size_t>((std::numeric_limits<int>::max)()))
            {
                // distributionは呼び出しごとに構築し直す(staticにすると初回の範囲で固定されるため).
                std::uniform_int_distribution<int> distrib{ 0, static_cast<int>(Count) - 1 };
                return static_cast<std::size_t>(distrib(detail::Engine()));
            }

            std::uniform_int_distribution<std::size_t> distrib{ 0, Count - 1 };
            return distrib(detail::Engine());
        }
    }

    /**********************************************************
    * @brief     : 指定範囲の整数を返す.
    * @param[in] : Min 最小値.
    * @param[in] : Max 最大値. Min以上.
    * @return    : Min以上Max以下の乱数.
    **********************************************************/
    inline int GetRandomPercentage(int Min, int Max)
    {
        // distributionは呼び出しごとにMin/Maxで構築し直す(staticにすると初回の範囲で固定されるため).
        std::uniform_int_distribution<> dis{ Min, Max };
        return dis(detail::Engine());
    }

    /**********************************************************
    * @brief     : 指定範囲の実数を返す.
    * @param[in] : Min 最小値.
    * @param[in] : Max 最大値. Min以上.
    * @return    : Min以上Max未満の乱数.
    **********************************************************/
    inline float GetRandomPercentage(float Min, float Max)
    {
        // distributionは呼び出しごとにMin/Maxで構築し直す(staticにすると初回の範囲で固定されるため).
        std::uniform_real_distribution<float> dis{ Min, Max };
        return dis(detail::Engine());
    }

    // 指定した値をランダムで返す. 空の場合は0.
    inline int GetRandomValue(const std::vector<int>& Values) {

        if (Values.empty()) { return 0; }

        // ランダムなインデックスを作成(エンジンは共有. 毎回random_deviceを叩かない).
        return Values[detail::RandomIndex(Values.size())];
    }
}
