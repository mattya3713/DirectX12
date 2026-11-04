#include "00_Game/50_Input/Mouse/Mouse.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include <initializer_list>

int main()
{
	ServiceLocator::Provide<Mouse>(nullptr);
	Mouse::Update();
	Mouse::CenterMouseCursor();
	Mouse::WrapCursorInScreen();
	if (Mouse::IsCursorInWindow()) { return 1; }
	if (Mouse::IsCursorInRegion({ 0.0f, 0.0f }, { 1.0f, 1.0f })) { return 2; }
	Mouse::SethWnd(nullptr);
	Mouse::SetWheelDirection(1);
	Mouse::SetCenterMouseCursor(true);
	Mouse::SetMouseGrab(true);
	Mouse::SetShowCursor(false);
	if (Mouse::GetWheelDirection() != 0 || Mouse::IsCenterMouseCursor() || Mouse::IsMouseGrab()) { return 3; }
	for (const DirectX::XMFLOAT2 point : { Mouse::GetCursorPosition(), Mouse::GetClientCursorPosition(),
		Mouse::GetPastCursorPosition(), Mouse::GetPastClientCursorPosition(), Mouse::GetClientCursorDelta() }) {
		if (point.x != 0.0f || point.y != 0.0f) { return 4; }
	}
	Mouse mouse{};
	ServiceLocator::Provide(&mouse);
	Mouse::SetWheelDirection(3);
	Mouse::SetCenterMouseCursor(true);
	Mouse::SetMouseGrab(true);
	if (Mouse::GetWheelDirection() != 3 || !Mouse::IsCenterMouseCursor() || !Mouse::IsMouseGrab()) { return 5; }
	ServiceLocator::Provide<Mouse>(nullptr);
	return 0;
}
