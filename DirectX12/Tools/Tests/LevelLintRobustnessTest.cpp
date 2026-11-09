#include "00_Game/00_Scene/Level/LevelLint.h"

int main()
{
	LevelLint::Options options{};
	options.MstcDir.clear();
	nlohmann::json root = {
		{ "PlayerSpawn", {{ "Position", {-1.0f, 0.0f, 0.0f} }} },
		{ "BossSpawn", {{ "RotationDeg", {-5.0f, 0.0f, 0.0f} }} }
	};
	if (!LevelLint::Run(root, options).IsClean()) { return 1; }
	root = {
		{ "Objects", {{{ "Mstc", 42 }}} },
		{ "EnemySpawns", {{{ "DefinitionId", 12 }, { "InstanceName", false }}} }
	};
	try {
		const auto report = LevelLint::Run(root, options);
		if (report.ErrorCount() != 3) { return 2; }
	}
	catch (const std::exception&) { return 3; }
	root = {{ "PlayerSpawn", {{ "Scale", {-1.0f, 1.0f, 1.0f} }} }};
	if (LevelLint::Run(root, options).WarningCount() != 1) { return 4; }
	// 先頭3要素が遠距離なら、後続の不正値もエラーとして別に報告する.
	root = {{ "EnemySpawns", {{{ "DefinitionId", "enemy" }, { "Position", {1000.0f, 0.0f, 0.0f, "invalid"} }}} }};
	options.FarPositionSq = 1.0f;
	const auto far_invalid{ LevelLint::Run(root, options) };
	if (far_invalid.ErrorCount() != 1 || far_invalid.WarningCount() != 1) { return 5; }
	// 座標が未指定なら、閾値が負でも遠距離の警告を出さない.
	root = {{ "EnemySpawns", { nlohmann::json::object() } }};
	options.FarPositionSq = -1.0f;
	if (LevelLint::Run(root, options).WarningCount() != 0) { return 6; }
	return 0;
}
