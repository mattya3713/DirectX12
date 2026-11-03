#include "10_Ggraphic/90_Legacy/PMX/AnimationClipTable.h"
#include <filesystem>
#include <fstream>

int main(int argc, char** argv)
{
	if (argc != 2) { return 1; }
	const std::filesystem::path root{ argv[1] };
	AnimationClipTable table{};
	table.Set("run", AnimationClipData{ 1.0f, 20.0f, 30.0f });
	table.Set("run", AnimationClipData{ 2.0f, 24.0f, 60.0f });
	const auto file = root / "clips" / "table.txt";
	if (!table.Save(file.string())) { return 2; }
	AnimationClipTable loaded{};
	if (!loaded.Load(file.string())) { return 3; }
	const AnimationClipData* p_clip = loaded.Find("run");
	if (!p_clip || p_clip->StartFrame != 2.0f || p_clip->EndFrame != 24.0f || p_clip->Speed != 60.0f) { return 4; }
	if (loaded.Find("missing") != nullptr) { return 5; }
	std::ofstream blocker(root / "file");
	blocker << "block directory creation";
	blocker.close();
	try {
		if (table.Save((root / "file" / "table.txt").string())) { return 6; }
	}
	catch (...) { return 7; }
	if (loaded.Load((root / "missing.txt").string())) { return 8; }
	if (!loaded.Find("run")) { return 9; }
	return 0;
}