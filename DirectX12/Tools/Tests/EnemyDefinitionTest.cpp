#include <cassert>
#include <cstdlib>
#if defined(_DEBUG)
#include <crtdbg.h>
#endif
#include <limits>
#include <type_traits>

#include "00_Game/50_Enemy/Definition/EnemyDefinition.h"

static_assert(std::is_aggregate_v<EnemyDefinition>);

int main()
{
#if defined(_DEBUG)
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
#endif
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	EnemyDefinition definition {};
	assert(!definition.IsValid());
	const EnemyDefinition defaults = nlohmann::json{{ "Id", "default" }}.get<EnemyDefinition>();
	assert(defaults.IsValid() && defaults.DisplayName == "default");
	assert(defaults.MaxHP == definition.MaxHP && defaults.MoveSpeed == definition.MoveSpeed);
	definition.Id = "enemy";
	assert(definition.IsValid());
	definition.MaxHP = std::numeric_limits<float>::infinity();
	assert(!definition.IsValid());
	definition.MaxHP = 100.0f;
	definition.MoveSpeed = std::numeric_limits<float>::infinity();
	assert(!definition.IsValid());
	definition.MoveSpeed = std::numeric_limits<float>::quiet_NaN();
	assert(!definition.IsValid());
	definition.MoveSpeed = 3.0f;
	const nlohmann::json json = definition;
	const EnemyDefinition restored = json.get<EnemyDefinition>();
	assert(restored.IsValid() && restored.Id == definition.Id && restored.MaxHP == 100.0f);
	nlohmann::json existing{{ "AttackRef", "old_attack" }, { "RagdollDefId", "old_ragdoll" }, { "other", 42 }};
	to_json(existing, definition);
	assert(!existing.contains("AttackRef") && !existing.contains("RagdollDefId"));
	assert(existing.at("other") == 42);
	definition.AttackRef = "new_attack";
	definition.RagdollDefID = "new_ragdoll";
	to_json(existing, definition);
	assert(existing.at("AttackRef") == "new_attack" && existing.at("RagdollDefId") == "new_ragdoll");
}
