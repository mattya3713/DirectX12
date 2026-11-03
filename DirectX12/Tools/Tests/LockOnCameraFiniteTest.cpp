#include <cmath>
#include <limits>
#include "00_Game/30_Camera/60_LockOn/LockOnCamera.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"

namespace { float delta_time = 1.0f / 60.0f; }
float GameTime::GetDeltaTime() noexcept { return delta_time; }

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
    camera.SetBossPosition({ 2.0f, 0.0f, 5.0f });
    camera.Update();
    if (DirectX::XMMatrixIsNaN(camera.GetViewMatrix()) || DirectX::XMMatrixIsInfinite(camera.GetViewMatrix())) { return 3; }
    delta_time = std::numeric_limits<float>::quiet_NaN();
    camera.Update();
    if (DirectX::XMMatrixIsNaN(camera.GetViewMatrix()) || DirectX::XMMatrixIsInfinite(camera.GetViewMatrix())) { return 4; }
    delta_time = 1.0f / 60.0f;
    camera.Update();
    if (DirectX::XMMatrixIsNaN(camera.GetViewMatrix()) || DirectX::XMMatrixIsInfinite(camera.GetViewMatrix())) { return 5; }
    return 0;
}