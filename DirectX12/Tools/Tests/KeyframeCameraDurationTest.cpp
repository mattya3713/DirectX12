#include <cmath>
#include <vector>
#include <memory>
#include <limits>
#include <type_traits>
#include "00_Game/30_Camera/50_Keyframe/KeyframeCamera.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"

static_assert(std::is_aggregate_v<CameraKeyframe>);

static float g_DeltaTime{ 0.25f };
static bool g_IsPaused{};
float GameTime::GetDeltaTime() noexcept { return g_DeltaTime; }
bool GameTime::IsPaused() noexcept { return g_IsPaused; }

int main()
{
	std::vector<CameraKeyframe> frames{
		{ { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, 1.0f, 0.0f },
		{ { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, 1.0f, -0.5f },
		{ { 10.0f, 0.0f, 0.0f }, { 10.0f, 0.0f, 1.0f }, 1.0f, 1.0f }
	};
	if (frames[0].Easing != MyEasing::Type::Liner) { return 10; }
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

	// 非有限の区間は瞬間切替として扱う.
	for (const float invalid : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity() }) {
		frames[1].Duration = invalid;
		KeyframeCamera invalid_duration{ frames, false, {} };
		invalid_duration.Update();
		if (!std::isfinite(invalid_duration.GetPosition().x) || std::fabs(invalid_duration.GetPosition().x - 2.5f) > 0.001f) { return 6; }
	}
	frames[1].Duration = 0.0f;
	KeyframeCamera invalid_delta{ frames, false, {} };
	for (const float delta : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -0.1f }) {
		g_DeltaTime = delta;
		invalid_delta.Update();
		if (!std::isfinite(invalid_delta.GetPosition().x) || invalid_delta.GetPosition().x != 0.0f) { return 7; }
	}
	g_DeltaTime = 0.0f;
	invalid_delta.Update();
	if (invalid_delta.GetPosition().x != 0.0f) { return 9; }
	g_DeltaTime = 0.25f;
	invalid_delta.Update();
	if (std::fabs(invalid_delta.GetPosition().x - 2.5f) > 0.001f) { return 8; }

	// 相対座標と区間をまたぐ経過時間を、絶対座標に変換して補間する.
	std::vector<CameraKeyframe> relative_frames{
		{ { 10.0f, 0.0f, 0.0f }, { 10.0f, 0.0f, 1.0f }, 1.0f, 0.0f },
		{ { 4.0f, 0.0f, 0.0f }, { 4.0f, 0.0f, 1.0f }, 1.0f, 0.5f },
		{ { 8.0f, 0.0f, 0.0f }, { 8.0f, 0.0f, 1.0f }, 1.0f, 1.0f }
	};
	KeyframeCamera relative_camera{ relative_frames, true, {} };
	g_DeltaTime = 0.75f;
	g_IsPaused = true;
	relative_camera.Update();
	if (relative_camera.GetPosition().x != 10.0f) { return 11; }
	g_IsPaused = false;
	relative_camera.Update();
	if (std::fabs(relative_camera.GetPosition().x - 15.0f) > 0.001f) { return 12; }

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
