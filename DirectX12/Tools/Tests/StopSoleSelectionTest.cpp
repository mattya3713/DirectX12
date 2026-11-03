#include "30_Asset/RuntimeModel/MMdl/StopSoleSelection.h"

int main()
{
	Model::ModelData model{};
	XSkeleton::SkeletalData skeleton{};
	skeleton.Bones.resize(4);
	skeleton.SkinSlots.resize(4);
	for (int i{}; i < 4; ++i) { skeleton.SkinSlots[i].BoneIndex = i; }
	model.Vertices.resize(3);
	model.Vertices[0].BoneIndices[0] = 0;
	model.Vertices[1].BoneIndices[0] = 2;
	model.Vertices[1].Position.x = 1.0f;
	model.Vertices[2] = model.Vertices[0];
	model.Indices = { 0, 1, 2, 0 };
	std::vector<int> result[2]{};
	if (!StopSoleSelection::Build(model, skeleton, 0, 1, 2, 3, result)) { return 1; }
	if (result[0] != std::vector<int>{ 0 } || result[1] != std::vector<int>{ 1 }) { return 2; }
	model.Indices.push_back(3);
	if (StopSoleSelection::Build(model, skeleton, 0, 1, 2, 3, result)) { return 3; }
	if (!result[0].empty() || !result[1].empty()) { return 4; }
	model.Indices.pop_back();
	model.Vertices[0].BoneWeights[0] = -1.0f;
	if (StopSoleSelection::Build(model, skeleton, 0, 1, 2, 3, result)) { return 5; }
	return 0;
}