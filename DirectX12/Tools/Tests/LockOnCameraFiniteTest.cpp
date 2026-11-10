#include <cmath>
#include <limits>
#include "00_Game/30_Camera/60_LockOn/LockOnCamera.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"

namespace { float delta_time{ 1.0f / 60.0f }; }
float GameTime::GetDeltaTime() noexcept { return delta_time; }

int main()
{
    LockOnCamera camera{};
    const auto has_invalid_view{ [&camera]() {
        const auto view{ camera.GetViewMatrix() };
        return DirectX::XMMatrixIsNaN(view) || DirectX::XMMatrixIsInfinite(view);
    } };
    camera.SetPlayerPosition({ 0.0f, 0.0f, 0.0f });
    camera.SetBossPosition({ 0.0f, 0.0f, 5.0f });
    camera.Update();
    if (has_invalid_view()) { return 1; }
    // 座標が不正なフレームと、その後の復帰を確認する.
    camera.SetBossPosition({ std::numeric_limits<float>::quiet_NaN(), 0.0f, 5.0f });
    camera.Update();
    if (has_invalid_view()) { return 2; }
    camera.SetBossPosition({ 2.0f, 0.0f, 5.0f });
    camera.Update();
    if (has_invalid_view()) { return 3; }
    // 経過時間が不正な場合も有効な行列を保つ.
    delta_time = std::numeric_limits<float>::quiet_NaN();
    camera.Update();
    if (has_invalid_view()) { return 4; }
    delta_time = 1.0f / 60.0f;
    camera.Update();
    if (has_invalid_view()) { return 5; }
    return 0;
}