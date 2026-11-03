#include "99_Utility/Ragdoll/RagdollDefinition.h"

#include <type_traits>

static_assert(std::is_aggregate_v<RagdollBoneDesc>);
static_assert(std::is_aggregate_v<RagdollDefinition>);
static_assert(std::is_copy_constructible_v<RagdollDefinition>);
