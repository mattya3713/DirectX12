#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/AnimationPlayback.h"

#include <cmath>
#include <limits>
#include <type_traits>

static_assert(std::is_aggregate_v<MmdlPlayback::LocalPoseBlend>);
static_assert(std::is_aggregate_v<XSkeleton::Bone>);
static_assert(std::is_aggregate_v<XSkeleton::BoneAnimation>);
static_assert(std::is_aggregate_v<XSkeleton::AnimationClip>);
static_assert(std::is_aggregate_v<XSkeleton::SkeletalData>);

int main()
{
	if (MmdlPlayback::AdvanceTime(9.0f, 10.0f, 2.0f, true) != 1.0f ||
		MmdlPlayback::AdvanceTime(9.0f, 10.0f, 2.0f, false) != 10.0f ||
		MmdlPlayback::AdvanceTime(3.0f, 10.0f, -1.0f, false) != 3.0f ||
		MmdlPlayback::AdvanceTime(3.0f, 0.0f, 1.0f, true) != 0.0f) { return 1; }

	const DirectX::XMVECTOR fallback{ DirectX::XMVectorSet(7.0f, 8.0f, 9.0f, 0.0f) };
	const std::vector<XSkeleton::TimedKey<DirectX::XMFLOAT3>> empty_keys{};
	if (DirectX::XMVectorGetX(MmdlPlayback::InterpolateVector3Keys(empty_keys, 1.0f, fallback)) != 7.0f) { return 9; }
	const std::vector<XSkeleton::TimedKey<DirectX::XMFLOAT3>> position_keys{
		{ 0, { 0.0f, 0.0f, 0.0f } }, { 5, { 5.0f, 0.0f, 0.0f } },
		{ 5, { 8.0f, 0.0f, 0.0f } }, { 10, { 10.0f, 0.0f, 0.0f } } };
	if (DirectX::XMVectorGetX(MmdlPlayback::InterpolateVector3Keys(position_keys, -1.0f, fallback)) != 0.0f ||
		DirectX::XMVectorGetX(MmdlPlayback::InterpolateVector3Keys(position_keys, 5.0f, fallback)) != 5.0f ||
		DirectX::XMVectorGetX(MmdlPlayback::InterpolateVector3Keys(position_keys, 11.0f, fallback)) != 10.0f) { return 10; }
	const std::vector<XSkeleton::TimedKey<DirectX::XMFLOAT4>> rotation_keys{
		{ 0, { 0.0f, 0.0f, 0.0f, 1.0f } }, { 10, { 0.0f, 1.0f, 0.0f, 0.0f } } };
	const float nan_time{ std::numeric_limits<float>::quiet_NaN() };
	const float infinity{ std::numeric_limits<float>::infinity() };
	const DirectX::XMVECTOR nan_position{ MmdlPlayback::InterpolateVector3Keys(position_keys, nan_time, fallback) };
	const DirectX::XMVECTOR nan_rotation{ MmdlPlayback::InterpolateQuaternionKeys(rotation_keys, nan_time, fallback) };
	if (DirectX::XMVectorGetX(nan_position) != 7.0f || DirectX::XMVectorGetY(nan_position) != 8.0f ||
		DirectX::XMVectorGetX(nan_rotation) != 7.0f || DirectX::XMVectorGetY(nan_rotation) != 8.0f ||
		DirectX::XMVectorGetX(MmdlPlayback::InterpolateVector3Keys(position_keys, infinity, fallback)) != 10.0f ||
		DirectX::XMVectorGetW(MmdlPlayback::InterpolateQuaternionKeys(rotation_keys, -infinity, fallback)) != 1.0f) { return 12; }
	const DirectX::XMVECTOR rotation{ MmdlPlayback::InterpolateQuaternionKeys(rotation_keys, 5.0f, DirectX::XMQuaternionIdentity()) };
	if (std::fabs(DirectX::XMVectorGetY(rotation) - 0.70710678f) > 0.0001f ||
		std::fabs(DirectX::XMVectorGetW(rotation) - 0.70710678f) > 0.0001f) { return 11; }

	XSkeleton::SkeletalData skeleton{};
	skeleton.Bones.resize(2);
	skeleton.Bones[0].Name = "root";
	skeleton.Bones[1].Name = "child";
	if (skeleton.FindBoneIndex("root") != 0 || skeleton.FindBoneIndex("child") != 1 ||
		skeleton.FindBoneIndex("missing") != -1) { return 8; }
	skeleton.Bones[0].LocalBindMatrix._41 = 2.0f;
	skeleton.Bones[1].ParentIndex = 0;
	XSkeleton::AnimationClip clip{};
	clip.MaxTime = 10;
	clip.BoneAnimations.resize(1);
	clip.BoneAnimations[0].BoneIndex = 1;
	clip.BoneAnimations[0].PositionKeys = { { 0, { 0.0f, 0.0f, 0.0f } }, { 10, { 0.0f, 4.0f, 0.0f } } };
	DirectX::XMFLOAT3 start{}, end{};
	if (!MmdlPlayback::TrySampleUnblendedBoneSegment(skeleton, clip, 1, 5.0f,
		{ 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, start, end) ||
		std::fabs(start.x - 2.0f) > 0.0001f || std::fabs(start.y - 2.0f) > 0.0001f ||
		std::fabs(end.x - 2.0f) > 0.0001f || std::fabs(end.y - 3.0f) > 0.0001f) { return 2; }

	const DirectX::XMMATRIX source[] { DirectX::XMMatrixIdentity(), DirectX::XMMatrixIdentity() };
	MmdlPlayback::LocalPoseBlend blend{};
	blend.SourceLocals = source;
	blend.Elapsed = 0.1f;
	blend.Duration = 0.2f;
	if (!MmdlPlayback::TrySampleBoneSegment(skeleton, clip, 1, 5.0f,
		{}, {}, start, end, &blend) || std::fabs(start.y - 1.0f) > 0.0001f ||
		std::fabs(start.x - 2.0f) > 0.0001f) { return 3; }

	const unsigned char upper_mask[] { 0, 1 };
	blend.UpperMask = upper_mask;
	blend.UpperDuration = 0.05f;
	if (!MmdlPlayback::TrySampleBoneSegment(skeleton, clip, 1, 5.0f,
		{}, {}, start, end, &blend) || std::fabs(start.y - 2.0f) > 0.0001f) { return 6; }
	blend.UpperDuration = 0.0f;
	if (!MmdlPlayback::TrySampleBoneSegment(skeleton, clip, 1, 5.0f,
		{}, {}, start, end, &blend) || std::fabs(start.y - 2.0f) > 0.0001f) { return 7; }

	start = { 7.0f, 8.0f, 9.0f };
	end = { 10.0f, 11.0f, 12.0f };
	if (MmdlPlayback::TrySampleUnblendedBoneSegment(skeleton, clip, 1,
		std::numeric_limits<float>::quiet_NaN(), {}, {}, start, end) ||
		start.x != 7.0f || end.x != 10.0f) { return 4; }
	skeleton.Bones[1].ParentIndex = 1;
	if (MmdlPlayback::TrySampleUnblendedBoneSegment(skeleton, clip, 1, 5.0f,
		{}, {}, start, end) || start.x != 7.0f || end.x != 10.0f) { return 5; }
	// クリップを切り替えても、前のトラックや欠落ボーンの索引を残さない.
	XSkeleton::AnimationClip indexed_clip{};
	indexed_clip.BoneAnimations.resize(4);
	indexed_clip.BoneAnimations[0].BoneIndex = 1;
	indexed_clip.BoneAnimations[1].BoneIndex = -1;
	indexed_clip.BoneAnimations[2].BoneIndex = 2;
	indexed_clip.BoneAnimations[3].BoneIndex = 1;
	const XSkeleton::BoneAnimation* animation_index[2]{};
	MmdlPlayback::FillBoneAnimationIndex(&indexed_clip, animation_index);
	if (animation_index[0] || animation_index[1] != &indexed_clip.BoneAnimations[3]) { return 13; }
	indexed_clip.BoneAnimations.resize(1);
	indexed_clip.BoneAnimations[0].BoneIndex = 0;
	MmdlPlayback::FillBoneAnimationIndex(&indexed_clip, animation_index);
	if (animation_index[0] != &indexed_clip.BoneAnimations[0] || animation_index[1]) { return 14; }
	MmdlPlayback::FillBoneAnimationIndex(nullptr, animation_index);
	if (animation_index[0] || animation_index[1]) { return 15; }
	return 0;
}
