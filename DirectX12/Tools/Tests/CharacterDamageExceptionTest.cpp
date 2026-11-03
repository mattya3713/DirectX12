#include <utility>
#include "00_Game/10_Object/10_MeshObject/00_Character/Character.h"

struct CharacterDamageProbe : Character
{
    using Character::ApplyDamage;
};

static_assert(!noexcept(std::declval<CharacterDamageProbe&>().ApplyDamage(std::declval<const HitEvent&>())));
