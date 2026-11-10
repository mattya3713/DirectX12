#include "99_Utility/Async/AsyncModelLoader.h"
#include "99_Utility/Async/AsyncModelRequest.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlResource.h"
#include <array>
#include <atomic>
#include <thread>

int main()
{
	for (int iteration{}; iteration < 50; ++iteration)
	{
		AsyncModelLoader loader{};
		std::array<std::shared_ptr<AsyncModelRequest>, 24> requests{};
		std::array<std::thread, 24> threads{};
		std::atomic<bool> start{ false };
		for (std::size_t i{}; i < threads.size(); ++i) {
			threads[i] = std::thread([&, i]() {
				while (!start.load()) { std::this_thread::yield(); }
				requests[i] = loader.Request("same-model");
			});
		}
		start.store(true);
		for (auto& thread : threads) { thread.join(); }
		for (const auto& request : requests) {
			if (!request || request != requests[0] || !request->IsQueued()) { return 1; }
		}
		const int before{ MmdlResource::Parses.load() };
		loader.Initialize();
		loader.Shutdown();
		if (MmdlResource::Parses.load() != before + 1 || requests[0]->GetState() != eModelLoadState::CpuParsed) { return 2; }
		auto restart{ loader.Request("after-shutdown") };
		if (!restart || !restart->IsQueued()) { return 3; }
		loader.Initialize();
		loader.Shutdown();
		if (MmdlResource::Parses.load() != before + 2 || restart->GetState() != eModelLoadState::CpuParsed) { return 4; }
	}
	AsyncModelLoader idle{};
	for (int iteration{}; iteration < 1000; ++iteration)
	{
		if (!idle.Initialize()) { return 5; }
		idle.Shutdown();
	}
	return 0;
}
