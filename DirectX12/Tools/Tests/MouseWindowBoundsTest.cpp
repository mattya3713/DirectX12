#include <Windows.h>
#include "00_Game/50_Input/Mouse/Mouse.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

int main()
{
    ServiceLocator::Provide<Mouse>(nullptr);
    Mouse::CenterMouseCursor();
    Mouse unavailable{};
    ServiceLocator::Provide(&unavailable);
    Mouse::SetCenterMouseCursor(true);
    Mouse::CenterMouseCursor();
    ServiceLocator::Provide<Mouse>(nullptr);
    POINT cursor{};
    if (!GetCursorPos(&cursor)) { return 1; }
    HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, cursor.x - 10, cursor.y - 10,
        20, 20, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) { return 2; }
    Mouse mouse{};
    ServiceLocator::Provide(&mouse);
    Mouse::SethWnd(window);
    Mouse::Update();
    const bool inside = Mouse::IsCursorInWindow();
    SetWindowPos(window, nullptr, cursor.x + 100, cursor.y + 100, 20, 20, SWP_NOZORDER | SWP_NOACTIVATE);
    Mouse::Update();
    const bool outside = !Mouse::IsCursorInWindow();
    ServiceLocator::Provide<Mouse>(nullptr);
    DestroyWindow(window);
    return inside && outside ? 0 : 3;
}
