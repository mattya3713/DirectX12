#include <type_traits>
#include <utility>

#include "10_Ggraphic/20_Render/Particle/ParticleSystem.h"

static_assert(!std::is_nothrow_copy_assignable_v<ParticleSystem::EmitterParams>);
static_assert(!noexcept(std::declval<ParticleSystem&>().SetEmitterParams(
	std::declval<const ParticleSystem::EmitterParams&>())));
static_assert(noexcept(std::declval<const ParticleSystem&>().GetEmitterParams()));

int main()
{
	return 0;
}
