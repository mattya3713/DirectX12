#include "99_Utility/Ragdoll/RagdollComponent.h"
#include "99_Utility/Ragdoll/RagdollDefinition.h"

#include <cstdlib>
#include <crtdbg.h>
#include <exception>
#include <new>
#include <vector>

int g_AllocationsBeforeFailure{ -1 };

void* operator new(std::size_t Size)
{
	if (g_AllocationsBeforeFailure == 0) { g_AllocationsBeforeFailure = -1; throw std::bad_alloc{}; }
	if (g_AllocationsBeforeFailure > 0) { --g_AllocationsBeforeFailure; }
	if (void* p_memory = std::malloc(Size)) { return p_memory; }
	throw std::bad_alloc{};
}

void operator delete(void* pMemory) noexcept { std::free(pMemory); }
void operator delete(void* pMemory, std::size_t) noexcept { std::free(pMemory); }

int main()
{
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	std::set_terminate([] { std::_Exit(86); });
	RagdollDefinition definition{};
	definition.Bones.push_back(RagdollBoneDesc{ "root", -1 });
	definition.Bones.push_back(RagdollBoneDesc{ "child", 0 });
	const std::vector<DirectX::XMFLOAT3> pose{ { 0.0f, 2.0f, 0.0f }, { 0.0f, 3.0f, 0.0f } };
	int failures{ 0 };
	for (int allocation{ 0 }; allocation < 6; ++allocation) {
		RagdollComponent component{};
		component.SetDefinition(&definition);
		g_AllocationsBeforeFailure = allocation;
		try { component.Activate(pose); }
		catch (const std::bad_alloc&) { ++failures; }
		g_AllocationsBeforeFailure = -1;
		if (!component.IsActive()) {
			if (!component.GetBodyStates().empty() || !component.GetParentIndices().empty()) { return 1; }
			if (!component.Activate(pose) || component.GetBodyStates().size() != 2) { return 2; }
		}
	}
	return failures >= 3 ? 0 : 3;
}
