#include <memory>
#include <stdexcept>
#include <cstdlib>
#include <new>
#include <type_traits>
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"

float GameTime::GetDeltaTime() noexcept { return 1.0f / 60.0f; }
bool GameTime::IsPaused() noexcept { return false; }

static int g_FailAllocationAfter = -1;
void* operator new(std::size_t Size)
{
	if (g_FailAllocationAfter >= 0 && g_FailAllocationAfter-- == 0) { throw std::bad_alloc{}; }
	if (void* p_memory = std::malloc(Size ? Size : 1)) { return p_memory; }
	throw std::bad_alloc{};
}
void operator delete(void* pMemory) noexcept { std::free(pMemory); }
void operator delete(void* pMemory, std::size_t) noexcept { std::free(pMemory); }

class TestCamera final : public CameraBase
{
public:
	void Update() override {}
};

int main()
{
	static_assert(std::is_nothrow_copy_assignable_v<DirectX::XMFLOAT3>);
	static_assert(noexcept(std::declval<TestCamera&>().SetPosition(std::declval<const DirectX::XMFLOAT3&>())));
	static_assert(noexcept(std::declval<TestCamera&>().SetLook(std::declval<const DirectX::XMFLOAT3&>())));
	// 使用中の登録を差し替えた後、名前だけが残らない.
	CameraManager replaced_manager{};
	replaced_manager.Register("active", std::make_unique<TestCamera>());
	replaced_manager.SetActive("active");
	replaced_manager.Register("active", std::make_unique<TestCamera>());
	if (replaced_manager.GetActive() || !replaced_manager.GetActiveName().empty()) { return 12; }
	replaced_manager.SetActive("active");
	if (replaced_manager.GetActive() != replaced_manager.Find("active") || replaced_manager.GetActiveName() != "active") { return 13; }

	CameraManager manager{};
	auto camera = std::make_unique<TestCamera>();
	CameraBase* original = camera.get();
	manager.Register("main", std::move(camera));
	manager.SetActive("main");
	const std::string long_name(200, 'x');
	const std::string wrapped_name = long_name + "suffix";
	auto long_camera = std::make_unique<TestCamera>();
	CameraBase* long_camera_ptr = long_camera.get();
	manager.Register(long_name, std::move(long_camera));
	g_FailAllocationAfter = 0;
	CameraBase* found{};
	CameraBase* missing{};
	try {
		found = manager.Find(std::string_view{ wrapped_name.data(), long_name.size() });
		missing = manager.Find(wrapped_name);
	}
	catch (const std::bad_alloc&) {
		g_FailAllocationAfter = -1;
		return 16;
	}
	g_FailAllocationAfter = -1;
	if (found != long_camera_ptr || missing) { return 17; }
	int allocation_failures{};
	for (int i = 0; i < 5; ++i) {
		CameraManager probe{};
		auto before = std::make_unique<TestCamera>();
		CameraBase* before_ptr = before.get();
		probe.Register("main", std::move(before));
		probe.Register(long_name, std::make_unique<TestCamera>());
		probe.SetActive("main");
		bool allocation_failed{};
		g_FailAllocationAfter = i;
		try { probe.SetActive(long_name); }
		catch (const std::bad_alloc&) { allocation_failed = true; }
		g_FailAllocationAfter = -1;
		if (allocation_failed) {
			++allocation_failures;
			if (probe.GetActive() != before_ptr || probe.GetActiveName() != "main") { return 10; }
		}
	}
	if (allocation_failures == 0) { return 11; }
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
	// 現在の名前への参照を渡して同じ演出を再開しても、名前が壊れない.
	manager.PlayOneShot("alias", { frame });
	manager.PlayOneShot(manager.GetActiveName(), { frame });
	if (manager.GetActiveName() != "alias") { return 14; }
	manager.Update();
	if (manager.GetActive() != return_to) { return 15; }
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
