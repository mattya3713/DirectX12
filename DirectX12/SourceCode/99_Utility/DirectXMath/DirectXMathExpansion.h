#pragma once

#include <DirectXMath.h>
#include <concepts>
#include <cmath>
#include <limits>
#include <span>
#include <numbers>

namespace MathExpansion
{
    /**********************************************************
    * @brief     : 浮動小数点数を絶対誤差で比較する.
    *            : 許容誤差が有限なら、NaNや無限大は一致しない.
    * @param[in] : a       比較する値.
    * @param[in] : b       比較する値.
    * @param[in] : epsilon 許容誤差.
    * @return    : 誤差以内ならtrue.
    **********************************************************/
    template <std::floating_point T>
    [[nodiscard]] constexpr bool NearlyEqual(const T a, const T b, const T epsilon = std::numeric_limits<T>::epsilon()) noexcept
    {
        return std::abs(a - b) <= epsilon;
    }

    /**********************************************************
    * @brief     : 各成分を絶対誤差で比較する.
    * @param[in] : a       比較する値.
    * @param[in] : b       比較する値.
    * @param[in] : epsilon 許容誤差.
    * @return    : 全成分が誤差以内ならtrue.
    **********************************************************/
    [[nodiscard]] constexpr bool NearlyEqual(
        const DirectX::XMFLOAT3& a,
        const DirectX::XMFLOAT3& b,
        const float epsilon = std::numeric_limits<float>::epsilon()) noexcept
    {
        return NearlyEqual(a.x, b.x, epsilon) &&
            NearlyEqual(a.y, b.y, epsilon) &&
            NearlyEqual(a.z, b.z, epsilon);
    }
}

// XMFLOAT3の成分ごとの演算.
/**********************************************************
* @brief     : 成分ごとに加算する.
* @param[in] : lhs 左辺.
* @param[in] : rhs 右辺.
* @return    : 加算結果.
**********************************************************/
[[nodiscard]] constexpr DirectX::XMFLOAT3 operator+(const DirectX::XMFLOAT3& lhs, const DirectX::XMFLOAT3& rhs) noexcept
{
    return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
}

/**********************************************************
* @brief     : 成分ごとに減算する.
* @param[in] : lhs 左辺.
* @param[in] : rhs 右辺.
* @return    : 減算結果.
**********************************************************/
[[nodiscard]] constexpr DirectX::XMFLOAT3 operator-(const DirectX::XMFLOAT3& lhs, const DirectX::XMFLOAT3& rhs) noexcept
{
    return { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
}

/**********************************************************
* @brief     : 成分ごとに乗算する.
* @param[in] : lhs 左辺.
* @param[in] : rhs 右辺.
* @return    : 乗算結果.
**********************************************************/
[[nodiscard]] constexpr DirectX::XMFLOAT3 operator*(const DirectX::XMFLOAT3& lhs, const DirectX::XMFLOAT3& rhs) noexcept
{
    return { lhs.x * rhs.x, lhs.y * rhs.y, lhs.z * rhs.z };
}

/**********************************************************
* @brief     : 各成分にスカラーを掛ける.
* @param[in] : v      ベクトル.
* @param[in] : scalar スカラー.
* @return    : 乗算結果.
**********************************************************/
[[nodiscard]] constexpr DirectX::XMFLOAT3 operator*(const DirectX::XMFLOAT3& v, const float scalar) noexcept
{
    return { v.x * scalar, v.y * scalar, v.z * scalar };
}

/**********************************************************
* @brief     : 各成分にスカラーを掛ける.
* @param[in] : v      ベクトル.
* @param[in] : scalar スカラー.
* @return    : 乗算結果.
**********************************************************/
[[nodiscard]] constexpr DirectX::XMFLOAT3 operator*(const float scalar, const DirectX::XMFLOAT3& v) noexcept
{
    return v * scalar;
}

/**********************************************************
* @brief     : 各成分をスカラーで割る.
* @param[in] : v      ベクトル.
* @param[in] : scalar スカラー.
* @return    : 除算結果.
**********************************************************/
[[nodiscard]] constexpr DirectX::XMFLOAT3 operator/(const DirectX::XMFLOAT3& v, const float scalar) noexcept
{
    const float inv{ 1.0f / scalar };
    return { v.x * inv, v.y * inv, v.z * inv };
}

/**********************************************************
* @brief     : 成分ごとに加算する.
* @param[in,out]: lhs 左辺.
* @param[in]    : rhs 右辺.
* @return       : 更新後の左辺.
**********************************************************/
constexpr DirectX::XMFLOAT3& operator+=(DirectX::XMFLOAT3& lhs, const DirectX::XMFLOAT3& rhs) noexcept
{
    lhs.x += rhs.x; lhs.y += rhs.y; lhs.z += rhs.z;
    return lhs;
}

/**********************************************************
* @brief     : 成分ごとに減算する.
* @param[in,out]: lhs 左辺.
* @param[in]    : rhs 右辺.
* @return       : 更新後の左辺.
**********************************************************/
constexpr DirectX::XMFLOAT3& operator-=(DirectX::XMFLOAT3& lhs, const DirectX::XMFLOAT3& rhs) noexcept
{
    lhs.x -= rhs.x; lhs.y -= rhs.y; lhs.z -= rhs.z;
    return lhs;
}

/**********************************************************
* @brief     : 成分ごとに乗算する.
* @param[in,out]: lhs 左辺.
* @param[in]    : rhs 右辺.
* @return       : 更新後の左辺.
**********************************************************/
constexpr DirectX::XMFLOAT3& operator*=(DirectX::XMFLOAT3& lhs, const DirectX::XMFLOAT3& rhs) noexcept
{
    lhs.x *= rhs.x; lhs.y *= rhs.y; lhs.z *= rhs.z;
    return lhs;
}

/**********************************************************
* @brief     : 各成分にスカラーを掛ける.
* @param[in,out]: lhs    左辺.
* @param[in]    : scalar スカラー.
* @return       : 更新後の左辺.
**********************************************************/
constexpr DirectX::XMFLOAT3& operator*=(DirectX::XMFLOAT3& lhs, const float scalar) noexcept
{
    lhs.x *= scalar; lhs.y *= scalar; lhs.z *= scalar;
    return lhs;
}

/**********************************************************
* @brief     : 各成分をスカラーで割る.
* @param[in,out]: lhs    左辺.
* @param[in]    : scalar スカラー.
* @return       : 更新後の左辺.
**********************************************************/
constexpr DirectX::XMFLOAT3& operator/=(DirectX::XMFLOAT3& lhs, const float scalar) noexcept
{
    const float inv{ 1.0f / scalar };
    lhs.x *= inv; lhs.y *= inv; lhs.z *= inv;
    return lhs;
}

/**********************************************************
* @brief     : 各成分を近似比較する.
* @param[in] : lhs 左辺.
* @param[in] : rhs 右辺.
* @return    : 全成分が誤差以内ならtrue.
**********************************************************/
[[nodiscard]] constexpr bool operator==(const DirectX::XMFLOAT3& lhs, const DirectX::XMFLOAT3& rhs) noexcept
{
    return MathExpansion::NearlyEqual(lhs, rhs);
}

/**********************************************************
* @brief     : 各成分を近似比較する.
* @param[in] : lhs 左辺.
* @param[in] : rhs 右辺.
* @return    : 近似一致しなければtrue.
**********************************************************/
[[nodiscard]] constexpr bool operator!=(const DirectX::XMFLOAT3& lhs, const DirectX::XMFLOAT3& rhs) noexcept
{
    return !(lhs == rhs);
}

/**********************************************************
* @brief     : 3要素の配列から各成分を設定する.
* @param[out]: out    設定先.
* @param[in] : values 設定する値.
**********************************************************/
constexpr void SetFromSpan(DirectX::XMFLOAT3& out, std::span<const float, 3> values) noexcept
{
    out.x = values[0];
    out.y = values[1];
    out.z = values[2];
}
