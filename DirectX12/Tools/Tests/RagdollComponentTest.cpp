#include "99_Utility/Ragdoll/RagdollComponent.h"
#include "99_Utility/Ragdoll/RagdollDefinition.h"

#include <cmath>
#include <vector>

int main()
{
	RagdollComponent component{};
	if (component.IsActive() || component.Activate({})) { return 1; }
	RagdollDefinition definition{};
	definition.Bones.push_back(RagdollBoneDesc{ "root", -1 });
	definition.Bones.push_back(RagdollBoneDesc{ "child", 0 });
	component.SetDefinition(&definition);
	const std::vector<DirectX::XMFLOAT3> pose{ { 0.0f, 4.0f, 0.0f }, { 0.0f, 5.0f, 0.0f } };
	if (!component.Activate(pose) || component.Activate(pose)) { return 2; }
	component.Update(0.1f, 20.0f, 0.5f);
	const auto& bodies{ component.GetBodyStates() };
	if (bodies.size() != 2 || bodies[0].Position.y >= 4.0f ||
		std::fabs((bodies[1].Position.y - bodies[0].Position.y) - 1.0f) > 0.0001f) { return 3; }
	const float expected_velocity{ -2.0f * std::exp(-0.05f) };
	if (std::fabs(bodies[0].Velocity.y - expected_velocity) > 0.0001f ||
		std::fabs(bodies[0].Position.y - (4.0f + expected_velocity * 0.1f)) > 0.0001f) { return 12; }
	const auto matrices{ component.GetBodyMatrices() };
	if (matrices.size() != 2 || std::fabs(matrices[0]._42 - bodies[0].Position.y) > 0.0001f) { return 4; }
	if (!component.Deactivate() || component.Deactivate() || component.IsActive() || !component.GetBodyStates().empty()) { return 5; }
	component.Reset();
	RagdollDefinition changed_definition{ definition };
	RagdollComponent reference{};
	RagdollComponent changed{};
	reference.SetDefinition(&definition);
	changed.SetDefinition(&changed_definition);
	const std::vector<DirectX::XMFLOAT3> near_ground{ { 0.0f, 0.1f, 0.0f }, { 0.0f, 1.1f, 0.0f } };
	if (!reference.Activate(near_ground) || !changed.Activate(near_ground)) { return 6; }
	changed_definition.Bones[1].ParentIndex = -1;
	if (changed.GetParentIndices().size() != 2 || changed.GetParentIndices()[1] != 0) { return 10; }
	reference.Update(0.1f);
	changed.Update(0.1f);
	if (std::fabs(reference.GetBodyStates()[1].Position.y - changed.GetBodyStates()[1].Position.y) > 0.0001f) { return 7; }
	changed_definition.Bones.push_back(RagdollBoneDesc{ "extra", 0 });
	reference.Update(0.1f);
	changed.Update(0.1f);
	if (changed.GetBodyStates().size() != 2 ||
		std::fabs(reference.GetBodyStates()[1].Position.y - changed.GetBodyStates()[1].Position.y) > 0.0001f) { return 8; }
	if (!changed.Deactivate() || !changed.Activate(near_ground) || changed.GetBodyStates().size() != 3) { return 9; }
	if (changed.GetParentIndices().size() != 3 || changed.GetParentIndices()[1] != -1) { return 11; }
	return 0;
}
