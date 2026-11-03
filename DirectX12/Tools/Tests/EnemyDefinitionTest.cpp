#include <cassert>
#include <limits>
#include <type_traits>

#include "00_Game/50_Enemy/Definition/EnemyDefinition.h"

static_assert(std::is_aggregate_v<EnemyDefinition>);

int main()
{
	EnemyDefinition definition {};
	assert(!definition.IsValid());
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
}
