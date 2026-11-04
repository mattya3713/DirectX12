#include "00_Game/60_Combat/CombatTuning.h"

#include <filesystem>

int wmain(int argc, wchar_t** argv)
{
	if (argc != 2) { return 1; }
	const std::filesystem::path directory{ argv[1] };
	const std::filesystem::path output{ directory / L"combat-tuning-test.json" };
	std::error_code error{};
	if (!std::filesystem::is_directory(directory, error) || error ||
		std::filesystem::exists(output, error) || error) { return 2; }
	if (CombatTuning::Save(directory)) { return 3; }
	CombatTuning::ResetToDefaults();
	const float original{ CombatTuning::Get().DodgeDistance };
	if (!CombatTuning::Save(output)) { return 4; }
	CombatTuning::Get().DodgeDistance = original + 1.0f;
	if (!CombatTuning::Load(output) || CombatTuning::Get().DodgeDistance != original) { return 5; }
	return 0;
}
