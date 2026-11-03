#include <cmath>
#include <vector>
#include "00_Game/30_Camera/50_Keyframe/KeyframeCamera.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"

float GameTime::GetDeltaTime() noexcept { return 0.25f; }
bool GameTime::IsPaused() noexcept { return false; }

int main()
{
	std::vector<CameraKeyframe> frames{
		{ { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, 1.0f, 0.0f },
		{ { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, 1.0f, -0.5f },
		{ { 10.0f, 0.0f, 0.0f }, { 10.0f, 0.0f, 1.0f }, 1.0f, 1.0f }
	};
	int finished{};
	KeyframeCamera camera{ frames, false, [&finished] { ++finished; } };
	camera.Update();
	if (std::fabs(camera.GetPosition().x - 2.5f) > 0.001f || finished != 0) { return 1; }
	camera.Update();
	camera.Update();
	camera.Update();
	if (std::fabs(camera.GetPosition().x - 10.0f) > 0.001f || finished != 1) { return 2; }
	camera.Update();
	if (finished != 1) { return 3; }
	frames[1].Duration = 0.0f;
	KeyframeCamera zero_camera{ frames, false, {} };
	zero_camera.Update();
	return std::fabs(zero_camera.GetPosition().x - 2.5f) < 0.001f ? 0 : 4;
}
