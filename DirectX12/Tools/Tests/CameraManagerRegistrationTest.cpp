#include <memory>
#include <stdexcept>
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"

float GameTime::GetDeltaTime() noexcept { return 1.0f / 60.0f; }
bool GameTime::IsPaused() noexcept { return false; }

class TestCamera final : public CameraBase
{
public:
	void Update() override {}
};

int main()
{
	CameraManager manager{};
	auto camera = std::make_unique<TestCamera>();
	CameraBase* original = camera.get();
	manager.Register("main", std::move(camera));
	manager.SetActive("main");
	bool rejected{};
	try { manager.Register("main", nullptr); }
	catch (const std::invalid_argument&) { rejected = true; }
	if (!rejected || manager.GetActive() != original || manager.Find("main") != original) { return 1; }
	manager.Update();
	manager.Register("replacement", std::make_unique<TestCamera>());
	manager.SetActive("replacement");
	if (manager.GetActive() != manager.Find("replacement")) { return 2; }
	const CameraKeyframe frame{ { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, 1.0f, 0.0f };
	CameraBase* return_to = manager.GetActive();
	manager.PlayOneShot("shot", { frame });
	manager.Update();
	if (manager.GetActive() != return_to) { return 3; }
	manager.PlayOneShot("shot", { frame });
	manager.PlayOneShot("shot", { frame });
	manager.Update();
	if (manager.GetActive() != return_to) { return 6; }
	CameraManager empty_manager{};
	empty_manager.PlayOneShot("shot", { frame });
	empty_manager.PlayOneShot("shot", { frame });
	try { empty_manager.Update(); }
	catch (const std::exception&) { return 4; }
	if (empty_manager.GetActive() != empty_manager.Find("shot")) { return 5; }
	manager.PlayOneShot("first", { frame });
	manager.PlayOneShot("second", { frame });
	manager.Update();
	if (manager.GetActive() != manager.Find("first")) { return 7; }
	manager.Update();
	if (manager.GetActive() != return_to) { return 8; }
	manager.PlayOneShot("first", { frame });
	manager.PlayOneShot("second", { frame });
	manager.PlayOneShot("first", { frame });
	manager.Update();
	return manager.GetActive() == return_to ? 0 : 9;
}
