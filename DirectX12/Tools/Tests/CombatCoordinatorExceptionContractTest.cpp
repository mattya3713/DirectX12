#include <utility>

#include "00_Game/60_Combat/CombatCoordinator.h"

static_assert(!noexcept(std::declval<CombatCoordinator&>().OnParrySuccess()));
static_assert(!noexcept(std::declval<CombatCoordinator&>().OnProjectileParrySuccess()));
