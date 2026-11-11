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
	// 途中で壊れたファイルを読んでも、それまでの一覧を保持する.
	const auto invalid_file{ root / "invalid.txt" };
	std::ofstream{ invalid_file } << "walk 0 30 30\nbroken 0 20";
	if (loaded.Load(invalid_file.string())) { return 10; }
	if (!loaded.Find("run") || loaded.Find("walk")) { return 11; }

	// 既存の空白区切りを維持し、末尾改行のないファイルも読み込む.
	const auto valid_file{ root / "valid.txt" };
	std::ofstream{ valid_file } << " walk 0\n30 30\tturn 1 2 60";
	if (!loaded.Load(valid_file.string()) || loaded.Find("run") || !loaded.Find("walk") || !loaded.Find("turn"))
	{
		return 12;
	}
	std::ofstream{ valid_file } << "\n \t";
	if (!loaded.Load(valid_file.string()) || loaded.Find("walk")) { return 13; }
	return 0;
}