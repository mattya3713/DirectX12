#pragma once
#include "MMdlSkeletonData.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace MmdlPlayback {
/**********************************************************
* @brief     : クリップのトラックをボーン番号で引けるようにする.
* @param[in] : pClip    再生クリップ(nullなら全てバインド姿勢).
* @param[out]: OutIndex ボーン数分の索引. キーのないボーンはnullptr.
**********************************************************/
inline void FillBoneAnimationIndex(const XSkeleton::AnimationClip* pClip,
	std::span<const XSkeleton::BoneAnimation*> OutIndex) noexcept
{
	std::fill(OutIndex.begin(), OutIndex.end(), nullptr);
	if (!pClip) { return; }

	for (const XSkeleton::BoneAnimation& animation : pClip->BoneAnimations)
	{
		const int bone_index{ animation.BoneIndex };
		if (bone_index >= 0 && static_cast<std::size_t>(bone_index) < OutIndex.size())
		{
			OutIndex[bone_index] = &animation;
		}
	}
}

/**********************************************************
* @brief     : 再生時間を進め、終端で停止またはループする.
* @param[in] : Current  現在の再生時間.
* @param[in] : Duration クリップの長さ.
* @param[in] : Delta    経過時間(負数は0として扱う).
* @param[in] : Loop     ループする場合はtrue.
* @return    : 更新後の再生時間.
**********************************************************/
inline float AdvanceTime(float Current, float Duration, float Delta, bool Loop) noexcept
{
	if (Duration <= 0.0f) { return 0.0f; }
	const float next{ Current + (std::max)(Delta, 0.0f) };
	return Loop ? std::fmod(next, Duration) : (std::min)(next, Duration);
}

/**********************************************************
* @brief     : 位置または拡縮のキーを線形補間する.
* @param[in] : Keys         時刻順に並んだキー.
* @param[in] : Time         サンプリング時刻.
* @param[in] : DefaultValue キーがない場合や時刻がNaNの場合の値.
* @return    : 補間したベクトル.
**********************************************************/
inline DirectX::XMVECTOR InterpolateVector3Keys(
	const std::vector<XSkeleton::TimedKey<DirectX::XMFLOAT3>>& Keys, float Time, DirectX::XMVECTOR DefaultValue)
{
	if (std::isnan(Time)) { return DefaultValue; }
	if (Keys.empty()) { return DefaultValue; }
	if (Time <= static_cast<float>(Keys.front().Time)) { return DirectX::XMLoadFloat3(&Keys.front().Value); }
	if (Time >= static_cast<float>(Keys.back().Time))  { return DirectX::XMLoadFloat3(&Keys.back().Value); }

	for (size_t i{ 0 }; i + 1 < Keys.size(); ++i)
	{
		const float t0{ static_cast<float>(Keys[i].Time) };
		const float t1{ static_cast<float>(Keys[i + 1].Time) };
		if (Time < t0 || Time > t1) { continue; }

		const float t{ (t1 > t0) ? (Time - t0) / (t1 - t0) : 0.0f };
		return DirectX::XMVectorLerp(DirectX::XMLoadFloat3(&Keys[i].Value), DirectX::XMLoadFloat3(&Keys[i + 1].Value), t);
	}
	return DefaultValue;
}

/**********************************************************
* @brief     : 回転キーを球面線形補間する.
* @param[in] : Keys         時刻順に並んだキー.
* @param[in] : Time         サンプリング時刻.
* @param[in] : DefaultValue キーがない場合や時刻がNaNの場合の値.
* @return    : 補間した回転.
**********************************************************/
inline DirectX::XMVECTOR InterpolateQuaternionKeys(
	const std::vector<XSkeleton::TimedKey<DirectX::XMFLOAT4>>& Keys, float Time, DirectX::XMVECTOR DefaultValue)
{
	if (std::isnan(Time)) { return DefaultValue; }
	if (Keys.empty()) { return DefaultValue; }
	if (Time <= static_cast<float>(Keys.front().Time)) { return DirectX::XMLoadFloat4(&Keys.front().Value); }
	if (Time >= static_cast<float>(Keys.back().Time))  { return DirectX::XMLoadFloat4(&Keys.back().Value); }

	for (size_t i{ 0 }; i + 1 < Keys.size(); ++i)
	{
		const float t0{ static_cast<float>(Keys[i].Time) };
		const float t1{ static_cast<float>(Keys[i + 1].Time) };
		if (Time < t0 || Time > t1) { continue; }

		const float t{ (t1 > t0) ? (Time - t0) / (t1 - t0) : 0.0f };
		return DirectX::XMQuaternionSlerp(DirectX::XMLoadFloat4(&Keys[i].Value), DirectX::XMLoadFloat4(&Keys[i + 1].Value), t);
	}
	return DefaultValue;
}

/**********************************************************
* @brief     : ボーンのローカル姿勢を取得する.
*              欠落キーには各成分の既定値を使う.
* @param[in] : Bone       対象ボーン.
* @param[in] : pAnimation クリップ内のトラック(nullならバインド姿勢).
* @param[in] : Time       サンプリング時刻.
* @return    : ローカル姿勢行列.
**********************************************************/
inline DirectX::XMMATRIX SampleBoneLocalTransform(const XSkeleton::Bone& Bone,
	const XSkeleton::BoneAnimation* pAnimation, float Time) noexcept
{
	if (!pAnimation) { return DirectX::XMLoadFloat4x4(&Bone.LocalBindMatrix); }
	const DirectX::XMVECTOR rotation{ InterpolateQuaternionKeys(pAnimation->RotationKeys, Time, DirectX::XMQuaternionIdentity()) };
	const DirectX::XMVECTOR scale{ InterpolateVector3Keys(pAnimation->ScaleKeys, Time, DirectX::XMVectorSet(1.0f, 1.0f, 1.0f, 0.0f)) };
	const DirectX::XMVECTOR translation{ InterpolateVector3Keys(pAnimation->PositionKeys, Time, DirectX::XMVectorZero()) };
	return DirectX::XMMatrixAffineTransformation(scale, DirectX::XMVectorZero(), rotation, translation);
}

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : ボーン姿勢をブレンドするための参照と時間.
**********************************************************************************/
struct LocalPoseBlend final
{
	std::span<const DirectX::XMMATRIX> SourceLocals; // 遷移前の姿勢(非所有).
	std::span<const unsigned char> UpperMask;        // 上半身に含まれるボーン(非所有).
	float Elapsed       = 0.0f;  // 遷移開始からの経過時間(秒).
	float Duration      = 0.2f;  // 全身の遷移時間(秒).
	float UpperDuration = -1.0f; // 上半身の遷移時間(秒. 負数で全身と同じ).
};

/**********************************************************
* @brief     : ボーンに付属する線分をモデル座標で取得する.
* @param[in] : Skeleton  ボーン階層.
* @param[in] : Clip      アニメーションクリップ.
* @param[in] : BoneIndex 対象ボーンの番号.
* @param[in] : Time      サンプリング時刻.
* @param[in] : Start     ボーン座標での線分の始点.
* @param[in] : End       ボーン座標での線分の終点.
* @param[out]: OutStart  モデル座標での始点.
* @param[out]: OutEnd    モデル座標での終点.
* @param[in] : pBlend    ブレンド情報(nullならブレンドなし).
* @return    : bool      取得に成功した場合はtrue.
**********************************************************/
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
	DirectX::XMVECTOR start{ DirectX::XMLoadFloat3(&Start) };
	DirectX::XMVECTOR end{ DirectX::XMLoadFloat3(&End) };
	for (size_t depth{ 0 }; depth < Skeleton.Bones.size(); ++depth)
	{
		const size_t bone_index{ static_cast<size_t>(BoneIndex) };
		const XSkeleton::Bone& bone{ Skeleton.Bones[bone_index] };
		const XSkeleton::BoneAnimation* p_animation{ nullptr };
		for (const XSkeleton::BoneAnimation& animation : Clip.BoneAnimations)
		{
			if (animation.BoneIndex == BoneIndex) { p_animation = &animation; break; }
		}
		DirectX::XMMATRIX local{ SampleBoneLocalTransform(bone, p_animation, Time) };
		if (pBlend && pBlend->Elapsed < pBlend->Duration)
		{
			float alpha{ pBlend->Elapsed / pBlend->Duration };
			if (pBlend->UpperDuration >= 0.0f && !pBlend->UpperMask.empty() && pBlend->UpperMask[bone_index])
			{
				alpha = pBlend->UpperDuration == 0.0f ? 1.0f : std::clamp(pBlend->Elapsed / pBlend->UpperDuration, 0.0f, 1.0f);
			}
			DirectX::XMVECTOR src_scale{}, src_rotation{}, src_translation{};
			DirectX::XMVECTOR dst_scale{}, dst_rotation{}, dst_translation{};
			if (!DirectX::XMMatrixDecompose(&src_scale, &src_rotation, &src_translation, pBlend->SourceLocals[bone_index]) ||
				!DirectX::XMMatrixDecompose(&dst_scale, &dst_rotation, &dst_translation, local)) { return false; }
			const DirectX::XMVECTOR blended_scale{ DirectX::XMVectorLerp(src_scale, dst_scale, alpha) };
			const DirectX::XMVECTOR blended_rotation{ DirectX::XMQuaternionSlerp(DirectX::XMQuaternionNormalize(src_rotation),
				DirectX::XMQuaternionNormalize(dst_rotation), alpha) };
			const DirectX::XMVECTOR blended_translation{ DirectX::XMVectorLerp(src_translation, dst_translation, alpha) };
			local = DirectX::XMMatrixAffineTransformation(blended_scale, DirectX::XMVectorZero(),
				blended_rotation, blended_translation);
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

/**********************************************************
* @brief     : ブレンドせずにボーンに付属する線分を取得する.
*              IKや再生時計は変更しない.
* @param[in] : Skeleton  ボーン階層.
* @param[in] : Clip      アニメーションクリップ.
* @param[in] : BoneIndex 対象ボーンの番号.
* @param[in] : Time      サンプリング時刻.
* @param[in] : Start     ボーン座標での線分の始点.
* @param[in] : End       ボーン座標での線分の終点.
* @param[out]: OutStart  モデル座標での始点.
* @param[out]: OutEnd    モデル座標での終点.
* @return    : bool      取得に成功した場合はtrue.
**********************************************************/
inline bool TrySampleUnblendedBoneSegment(const XSkeleton::SkeletalData& Skeleton,
	const XSkeleton::AnimationClip& Clip, int BoneIndex, float Time,
	const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
	DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) noexcept
{
	return TrySampleBoneSegment(Skeleton, Clip, BoneIndex, Time, Start, End, OutStart, OutEnd, nullptr);
}
}
