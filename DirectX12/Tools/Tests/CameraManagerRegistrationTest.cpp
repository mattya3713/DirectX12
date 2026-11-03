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
	return manager.GetActive() == manager.Find("replacement") ? 0 : 2;
}
