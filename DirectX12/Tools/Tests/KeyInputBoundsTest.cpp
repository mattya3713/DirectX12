#include <vector>
#include <utility>
#include "00_Game/50_Input/KeyInput/KeyInput.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

static_assert(noexcept(KeyInput::Update()));
static_assert(noexcept(KeyInput::IsKeyPress(0)));
static_assert(noexcept(KeyInput::IsKeyDown(std::declval<const std::vector<int>&>())));
static_assert(noexcept(KeyInput::IsKeyUp(0)));
static_assert(noexcept(KeyInput::IsKeyRepeat(std::declval<const std::vector<int>&>())));
int main()
{
    KeyInput input{};
    ServiceLocator::Provide(&input);
    if (KeyInput::IsKeyDown(std::vector<int>{})) { return 1; }
    for (const int key : { -1, 256, 1000000 }) {
        if (KeyInput::IsKeyPress(key) || KeyInput::IsKeyDown(key) ||
            KeyInput::IsKeyUp(key) || KeyInput::IsKeyRepeat(key)) { return 2; }
    }
    const int valid = 65;
    if (KeyInput::IsKeyPress(valid) || KeyInput::IsKeyDown(valid) ||
        KeyInput::IsKeyUp(valid) || KeyInput::IsKeyRepeat(valid)) { return 3; }
    ServiceLocator::Provide<KeyInput>(nullptr);
    KeyInput::Update();
    return KeyInput::IsKeyPress(valid) || KeyInput::IsKeyDown(valid) ||
        KeyInput::IsKeyUp(valid) || KeyInput::IsKeyRepeat(valid) ? 4 : 0;
}
