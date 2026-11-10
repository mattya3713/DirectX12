#pragma once

#include <DirectXMath.h>
#include <span>
#include <DirectXMathConvert.inl>
#include <DirectXMathMatrix.inl>
#include "99_Utility\DirectXMath\DirectXMathExpansion.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/04.
* @brief     : 位置・回転・大きさをまとめる.
**********************************************************************************/
struct Transform final
{
    constexpr Transform() noexcept
        : Position{ 0.0f, 0.0f, 0.0f }
        , Rotation{ 0.0f, 0.0f, 0.0f }
        , Scale{ 1.0f, 1.0f, 1.0f }
    {
    }

    /**********************************************************
    * @brief     : 位置・回転・大きさを設定する.
    * @param[in] : InPosition 位置.
    * @param[in] : InRotation 回転.
    * @param[in] : InScale    大きさ.
    **********************************************************/
    explicit constexpr Transform(
        const DirectX::XMFLOAT3& InPosition,
        const DirectX::XMFLOAT3& InRotation = { 0.0f, 0.0f, 0.0f },
        const DirectX::XMFLOAT3& InScale = { 1.0f, 1.0f, 1.0f }) noexcept
        : Position{ InPosition }
        , Rotation{ InRotation }
        , Scale{ InScale }
    {
    }

    /**********************************************************
    * @brief     : 配列から位置・回転・大きさを設定する.
    * @param[in] : InPosition 位置.
    * @param[in] : InRotation 回転.
    * @param[in] : InScale    大きさ.
    **********************************************************/
    constexpr Transform(
        std::span<const float, 3> InPosition,
        std::span<const float, 3> InRotation,
        std::span<const float, 3> InScale) noexcept
        : Position{ InPosition[0], InPosition[1], InPosition[2] }
        , Rotation{ InRotation[0], InRotation[1], InRotation[2] }
        , Scale{ InScale[0], InScale[1], InScale[2] }
    {
    }

    // 行ベクトルに対し拡大・回転(Pitch/Yaw/Roll)・移動の順で行列を合成する.
    [[nodiscard]] DirectX::XMMATRIX GetMatrix() const noexcept
    {
        const DirectX::XMVECTOR position{ DirectX::XMLoadFloat3(&Position) };
        const DirectX::XMVECTOR rotation{ DirectX::XMLoadFloat3(&Rotation) };
        const DirectX::XMVECTOR scale{ DirectX::XMLoadFloat3(&Scale) };

        return DirectX::XMMatrixScalingFromVector(scale) *
            DirectX::XMMatrixRotationRollPitchYawFromVector(rotation) *
            DirectX::XMMatrixTranslationFromVector(position);
    }

    // 位置・回転・拡大率を成分ごとに加算する.
    [[nodiscard]] constexpr Transform operator+(const Transform& Other) const noexcept
    {
        return Transform{
            Position + Other.Position,
            Rotation + Other.Rotation,
            Scale + Other.Scale
        };
    }

    // 位置・回転・拡大率を成分ごとに減算する.
    [[nodiscard]] constexpr Transform operator-(const Transform& Other) const noexcept
    {
        return Transform{
            Position - Other.Position,
            Rotation - Other.Rotation,
            Scale - Other.Scale
        };
    }

    // 位置・回転・拡大率を成分ごとに乗算する(行列合成ではない).
    [[nodiscard]] constexpr Transform operator*(const Transform& Other) const noexcept
    {
        return Transform{
            Position * Other.Position,
            Rotation * Other.Rotation,
            Scale * Other.Scale
        };
    }

    // 位置・回転・拡大率に定数を乗算する.
    [[nodiscard]] constexpr Transform operator*(const float Scalar) const noexcept
    {
        return Transform{
            Position * Scalar,
            Rotation * Scalar,
            Scale * Scalar
        };
    }

    // 位置・回転・拡大率を定数で除算する.
    [[nodiscard]] constexpr Transform operator/(const float Scalar) const noexcept
    {
        return Transform{
            Position / Scalar,
            Rotation / Scalar,
            Scale / Scalar
        };
    }

    constexpr Transform& operator+=(const Transform& Other) noexcept
    {
        Position += Other.Position;
        Rotation += Other.Rotation;
        Scale += Other.Scale;
        return *this;
    }

    constexpr Transform& operator-=(const Transform& Other) noexcept
    {
        Position -= Other.Position;
        Rotation -= Other.Rotation;
        Scale -= Other.Scale;
        return *this;
    }

    constexpr Transform& operator*=(const Transform& Other) noexcept
    {
        Position *= Other.Position;
        Rotation *= Other.Rotation;
        Scale *= Other.Scale;
        return *this;
    }

    constexpr Transform& operator*=(const float Scalar) noexcept
    {
        Position *= Scalar;
        Rotation *= Scalar;
        Scale *= Scalar;
        return *this;
    }

    constexpr Transform& operator/=(const float Scalar) noexcept
    {
        Position /= Scalar;
        Rotation /= Scalar;
        Scale /= Scalar;
        return *this;
    }

    // 各成分を誤差を許して比較する.
    [[nodiscard]] constexpr bool operator==(const Transform& Other) const noexcept
    {
        return Position == Other.Position &&
            Rotation == Other.Rotation &&
            Scale == Other.Scale;
    }

    [[nodiscard]] constexpr bool operator!=(const Transform& Other) const noexcept
    {
        return !(*this == Other);
    }

    DirectX::XMFLOAT3 Position; // 位置.
    DirectX::XMFLOAT3 Rotation; // オイラー角 (Pitch, Yaw, Roll、ラジアン).
    DirectX::XMFLOAT3 Scale;    // 大きさ.
};
