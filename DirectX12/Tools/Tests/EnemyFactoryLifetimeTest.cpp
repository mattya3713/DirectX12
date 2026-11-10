#include "stdafx.h"
#include <type_traits>
#include "00_Game/50_Enemy/Factory/EnemyFactory.h"

static_assert(std::is_constructible_v<EnemyFactory, EnemyDefinitionCatalog&>);
static_assert(std::is_constructible_v<EnemyFactory, const EnemyDefinitionCatalog&>);
static_assert(!std::is_constructible_v<EnemyFactory, EnemyDefinitionCatalog&&>);
static_assert(!std::is_constructible_v<EnemyFactory, const EnemyDefinitionCatalog&&>);
