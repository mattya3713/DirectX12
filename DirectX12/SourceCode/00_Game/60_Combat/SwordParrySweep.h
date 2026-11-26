#pragma once

#include <algorithm>
#include <cmath>
#include <span>
#include <numeric>

#include <DirectXMath.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/27.
* @brief     : 刀と体の、同一フレーム内での最初の接触を調べる.
**********************************************************************************/
namespace SwordParrySweep
{
	struct Sample final
	{
		DirectX::XMFLOAT3 Start;
		DirectX::XMFLOAT3 End;
		float Radius;
		float Fraction;
	};

	struct Contact final
	{
		DirectX::XMFLOAT3 Point;
		DirectX::XMFLOAT3 Normal;
		float Lower; // 接触直前の時刻の下限.
		float Upper; // 接触を確認した時刻.
		bool Hit;
	};

	namespace Detail
	{
		using DirectX::operator+;
		using DirectX::operator-;
		using DirectX::operator*;
		using DirectX::XMVECTOR;
		using DirectX::XMLoadFloat3;

		inline float Dot(DirectX::FXMVECTOR A, DirectX::FXMVECTOR B) noexcept
		{
			return DirectX::XMVectorGetX(DirectX::XMVector3Dot(A, B));
		}

		inline float Length(DirectX::FXMVECTOR Vector) noexcept
		{
			return std::sqrt(Dot(Vector, Vector));
		}

		inline float Separation(const Sample& A, const Sample& B, Contact& Out) noexcept
		{
			const auto a{ XMLoadFloat3(&A.Start) }, b{ XMLoadFloat3(&B.Start) };
			const auto u{ XMLoadFloat3(&A.End) - a }, v{ XMLoadFloat3(&B.End) - b }, w{ a - b };
			const float uu{ Dot(u, u) }, vv{ Dot(v, v) }, uv{ Dot(u, v) }, uw{ Dot(u, w) }, vw{ Dot(v, w) };
			constexpr float EPSILON{ 1.0e-10f };
			const float denominator{ uu * vv - uv * uv };
			float s{ denominator > EPSILON * uu * vv ? std::clamp((uv * vw - vv * uw) / denominator, 0.0f, 1.0f) : 0.0f };
			const float t{ vv > EPSILON ? std::clamp((uv * s + vw) / vv, 0.0f, 1.0f) : 0.0f };
			if (uu > EPSILON) { s = std::clamp((uv * t - uw) / uu, 0.0f, 1.0f); }
			const auto first{ a + s * u }, second{ b + t * v };
			const float distance{ Length(second - first) };
			const auto normal{ distance > 1.0e-6f ? (second - first) * (1.0f / distance) :
				DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f) };
			DirectX::XMStoreFloat3(&Out.Normal, normal);
			DirectX::XMStoreFloat3(&Out.Point, (first + A.Radius * normal + second - B.Radius * normal) * 0.5f);
			return distance - A.Radius - B.Radius;
		}

		inline float MotionBound(const Sample& A, const Sample& B) noexcept
		{
			return (std::max)(Length(XMLoadFloat3(&A.Start) - XMLoadFloat3(&B.Start)),
				Length(XMLoadFloat3(&A.End) - XMLoadFloat3(&B.End))) + std::abs(A.Radius - B.Radius);
		}
	}

	inline Sample At(const Sample& First, const Sample& Last, float Fraction) noexcept
	{
		const float t{ Last.Fraction > First.Fraction ? (Fraction - First.Fraction) / (Last.Fraction - First.Fraction) : 0.0f };
		const auto lerp = [t](const DirectX::XMFLOAT3& A, const DirectX::XMFLOAT3& B) noexcept {
			return DirectX::XMFLOAT3{ std::lerp(A.x, B.x, t), std::lerp(A.y, B.y, t), std::lerp(A.z, B.z, t) };
		};
		return { lerp(First.Start, Last.Start), lerp(First.End, Last.End), std::lerp(First.Radius, Last.Radius, t), Fraction };
	}

	namespace Detail
	{
		// 閉区間を時刻順に分け、端点の最大変位より遠い区間だけ除外する.
		inline Contact Search(const Sample& A0, const Sample& A1, const Sample& B0, const Sample& B1, int Depth) noexcept
		{
			Contact start{}, end{};
			const float gap{ Separation(A0, B0, start) };
			if (gap <= 0.0f) { start.Lower = A0.Fraction; start.Upper = A0.Fraction; start.Hit = true; return start; }
			const float end_gap{ Separation(A1, B1, end) };
			constexpr float SPATIAL_ROUNDING{ 0.000002f };
			const float movement{ MotionBound(A0, A1) + MotionBound(B0, B1) };
			if (std::min(gap, end_gap) > movement + SPATIAL_ROUNDING) { return {}; }
			if (Depth == 0 || A0.Fraction == A1.Fraction)
			{
				if (end_gap > 0.0f) { return {}; }
				end.Lower = A0.Fraction;
				end.Upper = A1.Fraction;
				end.Hit = true;
				return end;
			}
			const float middle{ std::midpoint(A0.Fraction, A1.Fraction) };
			const auto a{ At(A0, A1, middle) }, b{ At(B0, B1, middle) };
			const Contact left{ Search(A0, a, B0, b, Depth - 1) };
			return left.Hit ? left : Search(a, A1, b, B1, Depth - 1);
		}
	}

	// 両方の軌跡が存在する同じフレーム内区間を比較する. 点だけの軌跡も扱う.
	inline Contact FirstContact(std::span<const Sample> A, std::span<const Sample> B) noexcept
	{
		if (A.empty() || B.empty()) { return {}; }
		std::size_t ai{}, bi{};
		while (ai < A.size() && bi < B.size())
		{
			const auto& a0{ A[ai] }; const auto& a1{ A[(std::min)(ai + 1, A.size() - 1)] };
			const auto& b0{ B[bi] }; const auto& b1{ B[(std::min)(bi + 1, B.size() - 1)] };
			const float start{ (std::max)(a0.Fraction, b0.Fraction) }, end{ (std::min)(a1.Fraction, b1.Fraction) };
			if (start <= end)
			{
				constexpr int SUBDIVISIONS{ 10 };
				const Contact result{ Detail::Search(At(a0, a1, start), At(a0, a1, end),
					At(b0, b1, start), At(b0, b1, end), SUBDIVISIONS) };
				if (result.Hit) { return result; }
			}
			if (a1.Fraction <= b1.Fraction) { ++ai; }
			if (b1.Fraction <= a1.Fraction) { ++bi; }
		}
		return {};
	}

	// 既知の接触時刻との差は60 Hzで最大16.3 us. 探索区間に加えて20 usを同時扱いの余裕とする.
	inline constexpr float SIMULTANEOUS_SECONDS{ 0.00002f };

	inline bool BladeWins(const Contact& Blade, const Contact& Body, float FrameSeconds) noexcept
	{
		return Blade.Hit && (!Body.Hit || (Body.Lower - Blade.Upper) * FrameSeconds > SIMULTANEOUS_SECONDS);
	}
}
