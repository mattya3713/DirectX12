#include "00_Game/00_Scene/Level/LevelData.h"

int main(int argc, char** argv)
{
	if (argc != 2) { return 1; }
	const std::filesystem::path root{ argv[1] };
	const std::filesystem::path file{ root / "level.json" };
	LevelDesc level{};
	level.PlayerSpawn = LevelSpawnDesc{ true, { 1.0f, 2.0f, 3.0f }, 90.0f };
	level.Objects.emplace_back("arena.mstc", DirectX::XMFLOAT3{ 2.0f, 0.0f, 1.0f },
		DirectX::XMFLOAT3{}, DirectX::XMFLOAT3{ 1.0f, 1.0f, 1.0f });
	if (!LevelData::WriteToFile(file, level)) { return 2; }
	const LevelDesc loaded = LevelData::LoadFromFile(file);
	if (loaded.Objects.size() != 1 || loaded.Objects[0].MstcFile != "arena.mstc" ||
		!loaded.PlayerSpawn.HasValue || loaded.PlayerSpawn.Position.x != 1.0f || loaded.PlayerSpawn.YawDeg != 90.0f) { return 3; }
	if (LevelData::WriteToFile(root, level)) { return 4; }
	const nlohmann::json invalid = {{ "Objects", {{{ "Mstc", 42 }}} }};
	bool parse_failed = false;
	try { (void)LevelData::Parse(invalid); }
	catch (const nlohmann::json::exception&) { parse_failed = true; }
	if (!parse_failed) { return 5; }
	{
		std::ofstream output{ file };
		output << invalid.dump();
		if (!output) { return 6; }
	}
	const LevelDesc invalid_loaded = LevelData::LoadFromFile(file);
	if (!invalid_loaded.Objects.empty() || invalid_loaded.PlayerSpawn.HasValue) { return 7; }
	return 0;
}