#include "10_Ggraphic/10_Device/DirectX/RenderBatchOrder.h"

int main()
{
	const std::vector<uint32_t> empty{ 0, 1, 2 };
	if (RenderBatchOrder::Build(nullptr, 0) != empty) { return 1; }
	if (RenderBatchOrder::Build(nullptr, 3) != empty) { return 2; }
	const bool slots[]{ true, false, true, true };
	const std::vector<uint32_t> expected{ 0, 3, 5, 1, 6, 2 };
	if (RenderBatchOrder::Build(slots, 4) != expected) { return 3; }
	const bool single[]{ true };
	const std::vector<uint32_t> single_expected{ 0, 1, 3, 2 };
	if (RenderBatchOrder::Build(single, 1) != single_expected) { return 4; }
	const bool none[]{ false, false };
	if (RenderBatchOrder::Build(none, 2) != empty) { return 5; }
	return 0;
}