#include <type_traits>

#if defined(PLAYER_DECLARED_FIRST)
class Player;
#endif
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/PlayerAccessKeys.h"

static_assert(!std::is_default_constructible_v<PlayerAccess::ComboEconomyKey>);
static_assert(!std::is_default_constructible_v<PlayerAccess::MovementKey>);
static_assert(!std::is_default_constructible_v<PlayerAccess::FinisherKey>);

class Player
{
public:
	static void TestAccess() { PlayerAccess::ComboEconomyKey key{}; (void)key; }
};

namespace PlayerState {
	class Idle
	{
	public:
		static void TestAccess() { PlayerAccess::MovementKey key{}; (void)key; }
	};
}

class MainScene
{
public:
	static void TestAccess() { PlayerAccess::FinisherKey key{}; (void)key; }
};

int main()
{
	Player::TestAccess();
	PlayerState::Idle::TestAccess();
	MainScene::TestAccess();
	return 0;
}
