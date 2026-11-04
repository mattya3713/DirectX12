#include "00_Game/50_Input/Mouse/Mouse.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

int main()
{
	ServiceLocator::Provide<Mouse>(nullptr);
	Mouse::Update();
	Mouse::CenterMouseCursor();
	Mouse::WrapCursorInScreen();
	if (Mouse::IsCursorInWindow()) { return 1; }
	if (Mouse::IsCursorInRegion({ 0.0f, 0.0f }, { 1.0f, 1.0f })) { return 2; }
	return 0;
}
