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
	// 型が不正な項目は例外で中断せず報告する.
	root = {
		{ "Objects", {{{ "Mstc", 42 }}} },
		{ "EnemySpawns", {{{ "DefinitionId", 12 }, { "InstanceName", false }}} }
	};
	try {
		const auto report{ LevelLint::Run(root, options) };
		if (report.ErrorCount() != 3) { return 2; }
	}
	catch (const std::exception&) { return 3; }
	// 負のスケールは警告する.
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

	// floatの範囲を超える座標は、距離ではなく非有限値としてエラーにする.
	root = {{ "PlayerSpawn", {{ "Position", {1.0e300, 0.0, 0.0} }} }};
	const auto overflow{ LevelLint::Run(root, options) };
	if (overflow.ErrorCount() != 1 || overflow.WarningCount() != 0) { return 7; }
	if (overflow.Issues[0].Path != "PlayerSpawn.Position") { return 8; }

	// 同じインスタンス名は、2件目以降だけを警告する.
	root = {{ "EnemySpawns", {
		{{ "DefinitionId", "enemy" }, { "InstanceName", "same" }},
		{{ "DefinitionId", "enemy" }, { "InstanceName", "same" }},
		{{ "DefinitionId", "enemy" }, { "InstanceName", "same" }}
	} }};
	const auto duplicates{ LevelLint::Run(root, options) };
	if (duplicates.ErrorCount() != 0 || duplicates.WarningCount() != 2) { return 9; }
	if (duplicates.Issues[0].Path != "EnemySpawns[1].InstanceName" ||
		duplicates.Issues[1].Path != "EnemySpawns[2].InstanceName") { return 10; }

	// ディレクトリをモデルに指定した場合も、配置の検証は続ける.
	options.MstcDir = ".";
	root = {{ "Objects", {{{ "Mstc", "." }, { "Position", "invalid" }}} }};
	const auto directory{ LevelLint::Run(root, options) };
	if (directory.WarningCount() != 1 || directory.ErrorCount() != 1) { return 11; }
	if (directory.Issues[0].Path != "Objects[0].Mstc" ||
		directory.Issues[1].Path != "Objects[0].Position") { return 12; }
	return 0;
}
