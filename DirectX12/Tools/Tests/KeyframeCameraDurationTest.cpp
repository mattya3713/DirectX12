#include <cmath>
#include <vector>
#include <memory>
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
	if (std::fabs(zero_camera.GetPosition().x - 2.5f) >= 0.001f) { return 4; }

	// 完了通知中にカメラを破棄しても、通知先は呼び出しが終わるまで残る.
	auto owner = std::make_shared<int>(1);
	std::weak_ptr<int> weak = owner;
	bool alive_during_callback{};
	std::unique_ptr<KeyframeCamera> self_destroying{};
	self_destroying = std::make_unique<KeyframeCamera>(std::vector<CameraKeyframe>{ frames.front() }, false,
		[keep = std::move(owner), &weak, &alive_during_callback, &self_destroying]() {
			auto* p_camera = &self_destroying;
			auto* p_weak = &weak;
			auto* p_alive = &alive_during_callback;
			p_camera->reset();
			*p_alive = !p_weak->expired();
		});
	self_destroying->Update();
	if (self_destroying || !alive_during_callback || !weak.expired()) { return 5; }
	return 0;
}
