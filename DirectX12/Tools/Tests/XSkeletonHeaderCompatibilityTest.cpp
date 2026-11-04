#include "10_Ggraphic/90_Legacy/X/XSkeletonData.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlSkeletonData.h"

#include <type_traits>

static_assert(std::is_aggregate_v<XSkeleton::Bone>);
static_assert(std::is_aggregate_v<XSkeleton::SkeletalData>);

int main()
{
	XSkeleton::SkeletalData data{};
	XSkeleton::Bone bone{};
	if (bone.ParentIndex != XSkeleton::NoParentIndex || data.TicksPerSecond != 4800) { return 1; }
	bone.Name = "root";
	data.Bones.push_back(bone);
	if (data.FindBoneIndex("root") != 0 || data.FindBoneIndex("missing") != -1) { return 2; }
	XSkeleton::SkinSlot slot{};
	if (slot.MeshTransform._11 != 1.0f || !data.VertexTransforms.empty()) { return 3; }
	return 0;
}
