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
	return 0;
}
