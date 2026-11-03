#include <cmath>
#include <limits>
#include "00_Game/30_Camera/60_LockOn/LockOnCamera.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"

float GameTime::GetDeltaTime() noexcept { return 1.0f / 60.0f; }

int main()
{
    LockOnCamera camera{};
    camera.SetPlayerPosition({ 0.0f, 0.0f, 0.0f });
    camera.SetBossPosition({ 0.0f, 0.0f, 5.0f });
    camera.Update();
    if (DirectX::XMMatrixIsNaN(camera.GetViewMatrix()) || DirectX::XMMatrixIsInfinite(camera.GetViewMatrix())) { return 1; }
    camera.SetBossPosition({ std::numeric_limits<float>::quiet_NaN(), 0.0f, 5.0f });
    camera.Update();
    if (DirectX::XMMatrixIsNaN(camera.GetViewMatrix()) || DirectX::XMMatrixIsInfinite(camera.GetViewMatrix())) { return 2; }
    return 0;
}