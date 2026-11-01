#pragma once
#include "MMdlSkeletonData.h"

#include <algorithm>
#include <cmath>
#include <span>

namespace MmdlPlayback {
inline float AdvanceTime(float Current, float Duration, float Delta, bool Loop) noexcept
{
	if (Duration <= 0.0f) { return 0.0f; }
	const float next = Current + (std::max)(Delta, 0.0f);
	return Loop ? std::fmod(next, Duration) : (std::min)(next, Duration);
}

inline DirectX::XMVECTOR InterpolateVector3Keys(
	const std::vector<XSkeleton::TimedKey<DirectX::XMFLOAT3>>& Keys, float Time, DirectX::XMVECTOR DefaultValue)
{
	if (Keys.empty()) { return DefaultValue; }
	if (Time <= static_cast<float>(Keys.front().Time)) { return DirectX::XMLoadFloat3(&Keys.front().Value); }
	if (Time >= static_cast<float>(Keys.back().Time))  { return DirectX::XMLoadFloat3(&Keys.back().Value); }

	for (size_t i = 0; i + 1 < Keys.size(); ++i)
	{
		const float t0 = static_cast<float>(Keys[i].Time);
		const float t1 = static_cast<float>(Keys[i + 1].Time);
		if (Time < t0 || Time > t1) { continue; }

		const float t = (t1 > t0) ? (Time - t0) / (t1 - t0) : 0.0f;
		return DirectX::XMVectorLerp(DirectX::XMLoadFloat3(&Keys[i].Value), DirectX::XMLoadFloat3(&Keys[i + 1].Value), t);
	}
	return DefaultValue;
}

inline DirectX::XMVECTOR InterpolateQuaternionKeys(
	const std::vector<XSkeleton::TimedKey<DirectX::XMFLOAT4>>& Keys, float Time, DirectX::XMVECTOR DefaultValue)
{
	if (Keys.empty()) { return DefaultValue; }
	if (Time <= static_cast<float>(Keys.front().Time)) { return DirectX::XMLoadFloat4(&Keys.front().Value); }
	if (Time >= static_cast<float>(Keys.back().Time))  { return DirectX::XMLoadFloat4(&Keys.back().Value); }

	for (size_t i = 0; i + 1 < Keys.size(); ++i)
	{
		const float t0 = static_cast<float>(Keys[i].Time);
		const float t1 = static_cast<float>(Keys[i + 1].Time);
		if (Time < t0 || Time > t1) { continue; }

		const float t = (t1 > t0) ? (Time - t0) / (t1 - t0) : 0.0f;
		return DirectX::XMQuaternionSlerp(DirectX::XMLoadFloat4(&Keys[i].Value), DirectX::XMLoadFloat4(&Keys[i + 1].Value), t);
	}
	return DefaultValue;
}

// トラックが無い時だけバインド姿勢を使い、欠落キーは各成分の既定値で補う.
inline DirectX::XMMATRIX SampleBoneLocalTransform(const XSkeleton::Bone& Bone,
	const XSkeleton::BoneAnimation* pAnimation, float Time) noexcept
{
	if (!pAnimation) { return DirectX::XMLoadFloat4x4(&Bone.LocalBindMatrix); }
	const DirectX::XMVECTOR rotation = InterpolateQuaternionKeys(pAnimation->RotationKeys, Time, DirectX::XMQuaternionIdentity());
	const DirectX::XMVECTOR scale = InterpolateVector3Keys(pAnimation->ScaleKeys, Time, DirectX::XMVectorSet(1.0f, 1.0f, 1.0f, 0.0f));
	const DirectX::XMVECTOR translation = InterpolateVector3Keys(pAnimation->PositionKeys, Time, DirectX::XMVectorZero());
	return DirectX::XMMatrixAffineTransformation(scale, DirectX::XMVectorZero(), rotation, translation);
}

struct LocalPoseBlend
{
	std::span<const DirectX::XMMATRIX> SourceLocals;
	std::span<const unsigned char> UpperMask;
	float Elapsed = 0.0f;
	float Duration = 0.2f;
	float UpperDuration = -1.0f;
};

inline bool TrySampleBoneSegment(const XSkeleton::SkeletalData& Skeleton,
	const XSkeleton::AnimationClip& Clip, int BoneIndex, float Time,
	const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
	DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd, const LocalPoseBlend* pBlend) noexcept
{
	if (BoneIndex < 0 || static_cast<size_t>(BoneIndex) >= Skeleton.Bones.size() ||
		!std::isfinite(Time) || Time < 0.0f || Time > static_cast<float>(Clip.MaxTime) ||
		!std::isfinite(Start.x) || !std::isfinite(Start.y) || !std::isfinite(Start.z) ||
		!std::isfinite(End.x) || !std::isfinite(End.y) || !std::isfinite(End.z)) { return false; }
	if (pBlend && (!std::isfinite(pBlend->Elapsed) || pBlend->Elapsed < 0.0f ||
		!std::isfinite(pBlend->Duration) || pBlend->Duration <= 0.0f || !std::isfinite(pBlend->UpperDuration) ||
		pBlend->SourceLocals.size() != Skeleton.Bones.size() ||
		(!pBlend->UpperMask.empty() && pBlend->UpperMask.size() != Skeleton.Bones.size()))) { return false; }
	DirectX::XMVECTOR start = DirectX::XMLoadFloat3(&Start);
	DirectX::XMVECTOR end = DirectX::XMLoadFloat3(&End);
	for (size_t depth = 0; depth < Skeleton.Bones.size(); ++depth)
	{
		const XSkeleton::Bone& bone = Skeleton.Bones[static_cast<size_t>(BoneIndex)];
		const XSkeleton::BoneAnimation* p_animation = nullptr;
		for (const XSkeleton::BoneAnimation& animation : Clip.BoneAnimations)
		{
			if (animation.BoneIndex == BoneIndex) { p_animation = &animation; break; }
		}
		DirectX::XMMATRIX local = SampleBoneLocalTransform(bone, p_animation, Time);
		if (pBlend && pBlend->Elapsed < pBlend->Duration)
		{
			float alpha = pBlend->Elapsed / pBlend->Duration;
			if (pBlend->UpperDuration >= 0.0f && !pBlend->UpperMask.empty() && pBlend->UpperMask[static_cast<size_t>(BoneIndex)])
			{
				alpha = pBlend->UpperDuration == 0.0f ? 1.0f : std::clamp(pBlend->Elapsed / pBlend->UpperDuration, 0.0f, 1.0f);
			}
			DirectX::XMVECTOR src_scale{}, src_rotation{}, src_translation{};
			DirectX::XMVECTOR dst_scale{}, dst_rotation{}, dst_translation{};
			if (!DirectX::XMMatrixDecompose(&src_scale, &src_rotation, &src_translation, pBlend->SourceLocals[static_cast<size_t>(BoneIndex)]) ||
				!DirectX::XMMatrixDecompose(&dst_scale, &dst_rotation, &dst_translation, local)) { return false; }
			local = DirectX::XMMatrixAffineTransformation(DirectX::XMVectorLerp(src_scale, dst_scale, alpha),
				DirectX::XMVectorZero(), DirectX::XMQuaternionSlerp(DirectX::XMQuaternionNormalize(src_rotation),
					DirectX::XMQuaternionNormalize(dst_rotation), alpha),
				DirectX::XMVectorLerp(src_translation, dst_translation, alpha));
		}
		if (bone.ParentIndex < 0)
		{
			local.r[3] = DirectX::XMVectorSet(bone.LocalBindMatrix.m[3][0], DirectX::XMVectorGetY(local.r[3]),
				bone.LocalBindMatrix.m[3][2], 1.0f);
		}
		start = DirectX::XMVector3TransformCoord(start, local);
		end = DirectX::XMVector3TransformCoord(end, local);
		if (bone.ParentIndex == XSkeleton::NoParentIndex)
		{
			DirectX::XMFLOAT3 sampled_start{}, sampled_end{};
			DirectX::XMStoreFloat3(&sampled_start, start);
			DirectX::XMStoreFloat3(&sampled_end, end);
			if (!std::isfinite(sampled_start.x) || !std::isfinite(sampled_start.y) || !std::isfinite(sampled_start.z) ||
				!std::isfinite(sampled_end.x) || !std::isfinite(sampled_end.y) || !std::isfinite(sampled_end.z)) { return false; }
			OutStart = sampled_start;
			OutEnd = sampled_end;
			return true;
		}
		if (bone.ParentIndex < 0 || bone.ParentIndex >= BoneIndex) { return false; }
		BoneIndex = bone.ParentIndex;
	}
	return false;
}

// クリップの素の骨姿勢だけを読む. ブレンド・IKや再生時計は変更しない.
inline bool TrySampleUnblendedBoneSegment(const XSkeleton::SkeletalData& Skeleton,
	const XSkeleton::AnimationClip& Clip, int BoneIndex, float Time,
	const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
	DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) noexcept
{
	return TrySampleBoneSegment(Skeleton, Clip, BoneIndex, Time, Start, End, OutStart, OutEnd, nullptr);
}
}
