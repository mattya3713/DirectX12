#include "99_Utility/Singleton/SingletonTemplate.h"

#include <array>
#include <atomic>
#include <thread>
#include <type_traits>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/04.
* @brief     : シングルトン生成回数の確認用クラス.
* @pattern   : Singleton.
**********************************************************************************/
class TestSingleton final : public Singleton<TestSingleton>
{
	friend class Singleton<TestSingleton>;

public:
	static std::atomic<int> Constructions;

private:
	TestSingleton() { ++Constructions; }
};

std::atomic<int> TestSingleton::Constructions{ 0 };

int main()
{
	static_assert(!std::is_copy_constructible_v<TestSingleton>);
	static_assert(!std::is_copy_assignable_v<TestSingleton>);
	std::array<TestSingleton*, 8> instances{};
	std::array<std::thread, 8> threads{};
	for (size_t index{ 0 }; index < threads.size(); ++index) {
		threads[index] = std::thread{ [&instances, index] { instances[index] = TestSingleton::GetInstance(); } };
	}
	for (auto& thread : threads) { thread.join(); }
	if (TestSingleton::Constructions != 1 || !instances[0]) { return 1; }
	for (const auto* instance : instances) {
		if (instance != instances[0]) { return 2; }
	}
	return 0;
}
