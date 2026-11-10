#include "00_Game/00_Scene/Level/LevelData.h"

#include <array>
#include <iterator>

int main(int argc, char** argv)
{
	if (argc != 2) { return 1; }
	const std::filesystem::path root{ argv[1] };
	const std::filesystem::path file{ root / "level.json" };
	LevelDesc level{};
	level.PlayerSpawn = LevelSpawnDesc{ true, { 1.0f, 2.0f, 3.0f }, 90.0f };
	level.Objects.emplace_back("arena.mstc", DirectX::XMFLOAT3{ 2.0f, 0.0f, 1.0f },
		DirectX::XMFLOAT3{}, DirectX::XMFLOAT3{ 1.0f, 1.0f, 1.0f });
	level.EnemySpawns.emplace_back();
	level.EnemySpawns.back().DefinitionId = "enemy";
	level.Primitives.emplace_back();
	level.Primitives.back().Shape = ePrimitiveShape::Sphere;
	if (!LevelData::WriteToFile(file, level)) { return 2; }
	const LevelDesc loaded = LevelData::LoadFromFile(file);
	if (loaded.Objects.size() != 1 || loaded.Objects[0].MstcFile != "arena.mstc" ||
		loaded.EnemySpawns.size() != 1 || loaded.EnemySpawns[0].DefinitionId != "enemy" ||
		loaded.Primitives.size() != 1 || loaded.Primitives[0].Shape != ePrimitiveShape::Sphere ||
		!loaded.PlayerSpawn.HasValue || loaded.PlayerSpawn.Position.x != 1.0f || loaded.PlayerSpawn.YawDeg != 90.0f ||
		level.Objects.size() != 1 || level.EnemySpawns.size() != 1 || level.Primitives.size() != 1) { return 3; }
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
	// 図形の種類をJSONで往復する.
	const std::array<const char*, 4> shape_names{ "Box", "Plane", "Sphere", "Cylinder" };
	for (std::size_t i = 0; i < shape_names.size(); ++i) {
		const nlohmann::json input = { { "Primitives", {{{ "Shape", shape_names[i] }}} } };
		const LevelDesc shape_level = LevelData::Parse(input);
		if (shape_level.Primitives.size() != 1 || static_cast<int>(shape_level.Primitives[0].Shape) != static_cast<int>(i)) { return 8; }
		const auto serialized = LevelData::Serialize(shape_level);
		if (serialized["Primitives"][0]["Shape"] != shape_names[i]) { return 9; }
	}
	// Bossの位置は未指定と要素数不足で既存の既定値が異なる.
	const auto missing_position{ LevelData::Parse({ { "BossSpawn", nlohmann::json::object() } }) };
	if (missing_position.BossSpawn.Position.z != 8.0f) { return 10; }
	const auto short_position{ LevelData::Parse({ { "BossSpawn", {{ "Position", { 2.0f, 3.0f } }} } }) };
	if (short_position.BossSpawn.Position.x != 0.0f || short_position.BossSpawn.Position.z != 0.0f) { return 11; }
	// JSON文字列の変換失敗時は、既存ファイルを消さない.
	{
		std::ofstream output{ file, std::ios::binary | std::ios::trunc };
		output << "original level";
		if (!output) { return 12; }
	}
	level.Objects[0].MstcFile = std::string(1, static_cast<char>(0xFF));
	bool serialization_failed = false;
	try { (void)LevelData::WriteToFile(file, level); }
	catch (const nlohmann::json::exception&) { serialization_failed = true; }
	if (!serialization_failed) { return 13; }
	std::ifstream previous{ file, std::ios::binary };
	const std::string contents{ std::istreambuf_iterator<char>{ previous }, std::istreambuf_iterator<char>{} };
	if (contents != "original level") { return 14; }
	return 0;
}
