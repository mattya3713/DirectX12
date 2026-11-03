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
	const auto matrices{ component.GetBodyMatrices() };
	if (matrices.size() != 2 || std::fabs(matrices[0]._42 - bodies[0].Position.y) > 0.0001f) { return 4; }
	if (!component.Deactivate() || component.Deactivate() || component.IsActive() || !component.GetBodyStates().empty()) { return 5; }
	component.Reset();
	return 0;
}
