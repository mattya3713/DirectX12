#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "MMdlSkeletonData.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/27.
* @brief     : 手首の目標姿勢を肩と肘の回転へ変換する.
**********************************************************************************/
namespace SwordArmPose
{
	using DirectX::operator+;
	using DirectX::operator-;
	using DirectX::operator*;
	using DirectX::operator/;
	using DirectX::XMFLOAT3;
	using DirectX::XMMATRIX;
	using DirectX::XMVECTOR;

	inline constexpr float BONE_EPSILON{ 1.0e-5f };
	inline float Length(DirectX::FXMVECTOR Value) noexcept
	{
		return DirectX::XMVectorGetX(DirectX::XMVector3Length(Value));
	}
	inline float Dot(DirectX::FXMVECTOR A, DirectX::FXMVECTOR B) noexcept
	{
		return DirectX::XMVectorGetX(DirectX::XMVector3Dot(A, B));
	}
	inline XMFLOAT3 Store(DirectX::FXMVECTOR Value) noexcept
	{
		XMFLOAT3 result{};
		DirectX::XMStoreFloat3(&result, Value);
		return result;
	}

	struct Pose final
	{
		const XSkeleton::SkeletalData& Skeleton;
		std::vector<XMMATRIX>& Locals;
		std::vector<XMMATRIX>& Worlds;

		int Parent(int Joint) const noexcept { return Skeleton.Bones[Joint].ParentIndex; }

		void SetWorld(int Joint, const XMMATRIX& World) const noexcept
		{
			const int parent{ Parent(Joint) };
			Locals[Joint] = parent < 0 ? World : World * DirectX::XMMatrixInverse(nullptr, Worlds[parent]);
			for (int i{ Joint }; i < static_cast<int>(Worlds.size()); ++i)
			{
				const int ancestor{ Parent(i) };
				Worlds[i] = ancestor < 0 ? Locals[i] : Locals[i] * Worlds[ancestor];
			}
		}

		void Aim(int Joint, DirectX::FXMVECTOR From, DirectX::FXMVECTOR To) const noexcept
		{
			if (Length(From) < BONE_EPSILON || Length(To) < BONE_EPSILON) { return; }
			const auto from{ DirectX::XMVector3Normalize(From) };
			const auto to{ DirectX::XMVector3Normalize(To) };
			const float cosine{ std::clamp(Dot(from, to), -1.0f, 1.0f) };
			auto axis{ DirectX::XMVector3Cross(from, to) };
			if (Length(axis) < BONE_EPSILON)
			{
				if (cosine > 0.0f) { return; }
				const auto basis{ std::abs(DirectX::XMVectorGetY(from)) < 0.8f
					? DirectX::XMVectorSet(0, 1, 0, 0) : DirectX::XMVectorSet(1, 0, 0, 0) };
				axis = DirectX::XMVector3Cross(from, basis);
			}
			auto world{ Worlds[Joint] * DirectX::XMMatrixRotationAxis(axis, std::acos(cosine)) };
			world.r[3] = Worlds[Joint].r[3];
			SetWorld(Joint, world);
		}
	};

	struct Arm final
	{
		int Wrist;
		int Elbow;
		int Upper;

		bool IsValid() const noexcept { return Upper >= 0; }
	};

	inline Arm FindArm(const Pose& PoseState, const std::string& Hand) noexcept
	{
		const int wrist{ PoseState.Skeleton.FindBoneIndex(Hand) };
		const int elbow{ wrist >= 0 ? PoseState.Parent(wrist) : -1 };
		return { wrist, elbow, elbow >= 0 ? PoseState.Parent(elbow) : -1 };
	}

	inline float RotationChange(const XMMATRIX& A, const XMMATRIX& B) noexcept
	{
		XMVECTOR scale{}, qa{}, qb{}, position{};
		if (!DirectX::XMMatrixDecompose(&scale, &qa, &position, A) ||
			!DirectX::XMMatrixDecompose(&scale, &qb, &position, B)) { return 0.0f; }
		const float cosine{ std::abs(DirectX::XMVectorGetX(DirectX::XMQuaternionDot(qa, qb))) };
		return DirectX::XMConvertToDegrees(2.0f * std::acos(std::clamp(cosine, 0.0f, 1.0f)));
	}

	struct SolveResult final
	{
		XMFLOAT3 Elbow;
		std::array<float, 3> JointDegrees;
		float LengthError;
		bool Reached;
	};

	// 元ポーズの肘を曲げる向きを使い、回転だけで両方の腕の長さを保つ.
	inline SolveResult SolveArm(const Pose& PoseState, const Arm& Chain, const XMMATRIX& TargetWrist) noexcept
	{
		const auto upper{ PoseState.Worlds[Chain.Upper].r[3] };
		const auto elbow{ PoseState.Worlds[Chain.Elbow].r[3] };
		const auto wrist{ PoseState.Worlds[Chain.Wrist].r[3] };
		const float upper_length{ Length(elbow - upper) }, lower_length{ Length(wrist - elbow) };
		const auto offset{ TargetWrist.r[3] - upper };
		const float distance{ Length(offset) };
		if (upper_length < BONE_EPSILON || lower_length < BONE_EPSILON || distance < BONE_EPSILON) { return {}; }

		const XMVECTOR direction{ offset / distance };
		const float shortest{ std::abs(upper_length - lower_length) + BONE_EPSILON };
		const float longest{ upper_length + lower_length - BONE_EPSILON };
		const float clamped{ std::clamp(distance, shortest, longest) };
		auto pole{ elbow - upper - direction * Dot(elbow - upper, direction) };
		if (Length(pole) < BONE_EPSILON)
		{
			const auto basis{ std::abs(DirectX::XMVectorGetY(direction)) < 0.8f
				? DirectX::XMVectorSet(0, 1, 0, 0) : DirectX::XMVectorSet(1, 0, 0, 0) };
			pole = DirectX::XMVector3Cross(direction, basis);
		}
		const float along{ (upper_length * upper_length - lower_length * lower_length + clamped * clamped) / (2.0f * clamped) };
		const float bend{ std::sqrt((std::max)(0.0f, upper_length * upper_length - along * along)) };
		const auto goal_elbow{ upper + along * direction + bend * DirectX::XMVector3Normalize(pole) };
		const auto goal_wrist{ upper + clamped * direction };
		const std::array<XMMATRIX, 3> original{ PoseState.Locals[Chain.Upper], PoseState.Locals[Chain.Elbow], PoseState.Locals[Chain.Wrist] };

		PoseState.Aim(Chain.Upper, elbow - upper, goal_elbow - upper);
		const auto solved_elbow{ PoseState.Worlds[Chain.Elbow].r[3] };
		PoseState.Aim(Chain.Elbow, PoseState.Worlds[Chain.Wrist].r[3] - solved_elbow, goal_wrist - solved_elbow);
		auto hand{ TargetWrist };
		hand.r[3] = PoseState.Worlds[Chain.Wrist].r[3];
		PoseState.SetWorld(Chain.Wrist, hand);
		const float length_error{ (std::max)(std::abs(Length(solved_elbow - upper) - upper_length),
			std::abs(Length(hand.r[3] - solved_elbow) - lower_length)) };
		return { Store(goal_elbow), { RotationChange(original[0], PoseState.Locals[Chain.Upper]),
			RotationChange(original[1], PoseState.Locals[Chain.Elbow]), RotationChange(original[2], PoseState.Locals[Chain.Wrist]) },
			length_error, distance >= shortest && distance <= longest && Length(hand.r[3] - goal_wrist) < 0.002f };
	}
}
