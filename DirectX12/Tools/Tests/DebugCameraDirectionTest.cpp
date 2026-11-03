#include <cmath>
#include "00_Game/30_Camera/30_Debug/DebugCamera.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/50_Input/Input.h"

float GameTime::GetDeltaTime() noexcept { return 1.0f / 60.0f; }
const DirectX::XMFLOAT2 Input::GetClientCursorDelta() { return {}; }
const int Input::GetWheelDirection() { return 0; }
void Input::SetWheelDirection(const int) {}
void Input::SetCenterMouseCursor(const bool) {}
void Input::SetShowCursor(const bool&) {}
void Input::CenterMouseCursor() {}

int main()
{
	DebugCamera camera{};
	camera.SetYaw(0.0f);
	camera.SetPitch(0.0f);
	camera.Update(false);
	camera.SetYaw(DirectX::XM_PIDIV2);
	camera.Update(false);
	const DirectX::XMFLOAT3 direction = camera.GetForward();
	if (std::fabs(direction.x - 1.0f) >= 0.001f || std::fabs(direction.z) >= 0.001f) { return 1; }
	camera.FocusOn({ 0.0f, 1.0f, 0.0f });
	camera.Update(false);
	const DirectX::XMFLOAT3 focused_direction = camera.GetForward();
	if (std::fabs(focused_direction.x - 1.0f) >= 0.001f || std::fabs(focused_direction.z) >= 0.001f) { return 2; }
	camera.SetYaw(0.0f);
	camera.SetPitch(DirectX::XM_PIDIV4);
	camera.Update(false);
	const DirectX::XMFLOAT3 pitched_direction = camera.GetForward();
	if (std::fabs(pitched_direction.y + std::sin(DirectX::XM_PIDIV4)) >= 0.001f ||
		std::fabs(pitched_direction.z - std::cos(DirectX::XM_PIDIV4)) >= 0.001f) { return 3; }
	camera.FocusOn({ 2.0f, 3.0f, 4.0f });
	camera.Update(false);
	const DirectX::XMFLOAT3 focused_pitch = camera.GetForward();
	if (std::fabs(focused_pitch.y - pitched_direction.y) >= 0.001f ||
		std::fabs(focused_pitch.z - pitched_direction.z) >= 0.001f) { return 4; }
	camera.SetPitch(-DirectX::XM_PIDIV4);
	camera.Update(false);
	const DirectX::XMFLOAT3 opposite_pitch = camera.GetForward();
	return std::fabs(opposite_pitch.y - std::sin(DirectX::XM_PIDIV4)) < 0.001f ? 0 : 5;
}
