#include "stdafx.h"
#include <type_traits>
#include "00_Game/50_Enemy/Factory/PooledEnemyFactory.h"

static_assert(std::is_constructible_v<PooledEnemyFactory, EnemyDefinitionCatalog&>);
static_assert(std::is_constructible_v<PooledEnemyFactory, const EnemyDefinitionCatalog&, size_t>);
static_assert(!std::is_constructible_v<PooledEnemyFactory, EnemyDefinitionCatalog&&>);
static_assert(!std::is_constructible_v<PooledEnemyFactory, const EnemyDefinitionCatalog&&>);
static_assert(!std::is_constructible_v<PooledEnemyFactory, EnemyDefinitionCatalog&&, size_t>);
static_assert(!std::is_constructible_v<PooledEnemyFactory, const EnemyDefinitionCatalog&&, size_t>);
