#include <cassert>
#include <cmath>
#include <cstdlib>
#if defined(_DEBUG)
#include <crtdbg.h>
#endif
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

#include "00_Game/50_Enemy/Planner/EnemySpawnPlanner.h"

namespace
{

	// 配置1件分の入力を簡潔に組むための補助.
	LevelEnemySpawnDesc MakeSpawn(const std::string& DefinitionId, const std::string& InstanceName,
		const DirectX::XMFLOAT3& Position, const DirectX::XMFLOAT3& RotationDeg, const DirectX::XMFLOAT3& Scale)
	{
		LevelEnemySpawnDesc spawn{};
		spawn.DefinitionId = DefinitionId;
		spawn.InstanceName  = InstanceName;
		spawn.Position      = Position;
		spawn.RotationDeg   = RotationDeg;
		spawn.Scale         = Scale;
		return spawn;
	}

	// 許容誤差込みの float 比較.
	bool NearlyEqual(float A, float B)
	{
		return std::fabs(A - B) <= 1e-5f;
	}

}

int main(int argc, char** argv)
{
#if defined(_DEBUG)
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
#endif
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	if (argc != 2) { return 1; }
	const std::filesystem::path directory{ argv[1] };
	const std::filesystem::path file{ directory / "enemy-spawn-planner-test.json" };

	// 有効2件と不正1件(MaxHP<=0)の定義JSON.
	{
		std::ofstream out{ file };
		out << R"([
{"Id":"goblin","DisplayName":"Goblin","ModelId":"goblin_model","MaxHP":50.0,"MoveSpeed":4.0},
{"Id":"brute","DisplayName":"Brute","ModelId":"brute_model","MaxHP":300.0,"MoveSpeed":2.0},
{"Id":"broken","DisplayName":"Broken","MaxHP":0.0}
])";
	}
	assert(std::filesystem::exists(file));

	EnemyDefinitionCatalog catalog{};
	assert(catalog.Load(file));
	assert(catalog.GetSize() == 2); // 不正定義はLoad時に除外される.
	assert(catalog.Find("goblin") != nullptr && catalog.Find("brute") != nullptr);
	assert(catalog.Find("broken") == nullptr);

	const EnemyDefinition* goblin = catalog.Find("goblin");
	const EnemyDefinition* brute  = catalog.Find("brute");

	EnemySpawnPlanner planner{ catalog };

	const float nan_value = std::numeric_limits<float>::quiet_NaN();
	const std::vector<LevelEnemySpawnDesc> spawns{
		MakeSpawn("goblin", "alpha", { 1.0f, 2.0f, 3.0f }, { 90.0f, 180.0f, 270.0f }, { 2.0f, 2.0f, 2.0f }),
		MakeSpawn("unknown", "beta", { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f }),
		MakeSpawn("goblin", "gamma", { nan_value, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f }),
		MakeSpawn("goblin", "alpha", { 4.0f, 5.0f, 6.0f }, { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f }),
		MakeSpawn("brute", "", { 7.0f, 8.0f, 9.0f }, { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f }),
		MakeSpawn("brute", "", { 10.0f, 11.0f, 12.0f }, { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f }),
		MakeSpawn("unknown", "beta", { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f }),
		MakeSpawn("goblin", "beta", { 13.0f, 14.0f, 15.0f }, { 0.0f, 90.0f, 0.0f }, { 1.0f, 1.0f, 1.0f }),
	};

	const EnemySpawnPlan plan = planner.Plan(spawns);

	// 正常系はLevel順序を保ち、除外系はIssuesへ理由付きで残る.
	assert(plan.Count() == 4);
	assert(!plan.Empty());
	assert(plan.Issues.size() == 4);

	// 生成順序と参照先.
	assert(plan.Entries[0].SourceIndex == 0 && plan.Entries[0].Definition == goblin);
	assert(plan.Entries[1].SourceIndex == 4 && plan.Entries[1].Definition == brute);
	assert(plan.Entries[2].SourceIndex == 5 && plan.Entries[2].Definition == brute);
	assert(plan.Entries[3].SourceIndex == 7 && plan.Entries[3].Definition == goblin);

	// 除外理由と元の配置番号.
	assert(plan.Issues[0].SourceIndex == 1 && plan.Issues[0].DefinitionId == "unknown" &&
		plan.Issues[0].Reason == "unknown_definition");
	assert(plan.Issues[1].SourceIndex == 2 && plan.Issues[1].DefinitionId == "goblin" &&
		plan.Issues[1].Reason == "invalid_transform");
	assert(plan.Issues[2].SourceIndex == 3 && plan.Issues[2].DefinitionId == "goblin" &&
		plan.Issues[2].Reason == "duplicate_instance_name");
	assert(plan.Issues[3].SourceIndex == 6 && plan.Issues[3].DefinitionId == "unknown" &&
		plan.Issues[3].Reason == "unknown_definition");

	// 同名2件目は除外、空名は重複扱いせず2件とも採用.
	assert(plan.Entries[0].InstanceName == "alpha");
	assert(plan.Entries[1].InstanceName.empty() && plan.Entries[2].InstanceName.empty());
	// 最初に無効(未知ID)だった名前は消費されず、後から使える.
	assert(plan.Entries[3].InstanceName == "beta");

	// 位置・角度(度→ラジアン)・拡大率の変換.
	constexpr float DEG_TO_RAD = 3.14159265358979f / 180.0f;
	const EnemySpawnPlanEntry& first = plan.Entries[0];
	assert(NearlyEqual(first.Transform.Position.x, 1.0f) &&
		NearlyEqual(first.Transform.Position.y, 2.0f) &&
		NearlyEqual(first.Transform.Position.z, 3.0f));
	assert(NearlyEqual(first.Transform.Rotation.x, 90.0f * DEG_TO_RAD) &&
		NearlyEqual(first.Transform.Rotation.y, 180.0f * DEG_TO_RAD) &&
		NearlyEqual(first.Transform.Rotation.z, 270.0f * DEG_TO_RAD));
	assert(NearlyEqual(first.Transform.Scale.x, 2.0f) &&
		NearlyEqual(first.Transform.Scale.y, 2.0f) &&
		NearlyEqual(first.Transform.Scale.z, 2.0f));

	const EnemySpawnPlanEntry& last = plan.Entries[3];
	assert(NearlyEqual(last.Transform.Position.x, 13.0f) &&
		NearlyEqual(last.Transform.Position.y, 14.0f) &&
		NearlyEqual(last.Transform.Position.z, 15.0f));
	assert(NearlyEqual(last.Transform.Rotation.y, 90.0f * DEG_TO_RAD) &&
		NearlyEqual(last.Transform.Rotation.x, 0.0f) &&
		NearlyEqual(last.Transform.Rotation.z, 0.0f));

	// 空の入力では生成予定も除外情報も空.
	const EnemySpawnPlan empty_plan = planner.Plan({});
	assert(empty_plan.Empty() && empty_plan.Issues.empty());

	std::filesystem::remove(file);
	return 0;
}
