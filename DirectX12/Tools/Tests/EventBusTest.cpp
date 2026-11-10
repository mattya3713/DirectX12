#include "99_Utility/Event/EventBus.h"

#include <memory>
#include <stdexcept>
#include <type_traits>
#include <vector>

struct TestEvent final { int Value; };
struct OtherEvent final {};

static_assert(!std::is_copy_constructible_v<EventBus>, "EventBus is not copyable.");
static_assert(!std::is_copy_assignable_v<EventBus>, "EventBus is not copy-assignable.");
static_assert(!std::is_move_constructible_v<EventBus>, "EventBus is not movable.");
static_assert(!std::is_move_assignable_v<EventBus>, "EventBus is not move-assignable.");

int main()
{
	EventBus bus{};
	std::vector<int> calls{};
	bus.Subscribe<TestEvent>([&](const TestEvent& Event) {
		calls.push_back(Event.Value);
		bus.UnsubscribeAll<TestEvent>();
		bus.Subscribe<TestEvent>([&](const TestEvent& Next) { calls.push_back(Next.Value * 10); });
	});
	bus.Subscribe<TestEvent>([&](const TestEvent& Event) { calls.push_back(Event.Value + 1); });
	bus.Publish(OtherEvent{});
	bus.Publish(TestEvent{ 2 });
	if (calls != std::vector<int>{ 2, 3 }) { return 1; }
	bus.Publish(TestEvent{ 4 });
	if (calls != std::vector<int>{ 2, 3, 40 }) { return 2; }
	bus.UnsubscribeAll<TestEvent>();
	bus.Publish(TestEvent{ 5 });
	if (calls.size() != 3) { return 3; }
	bus.Subscribe<OtherEvent>([count = 0, &calls](const OtherEvent&) mutable { calls.push_back(++count); });
	bus.Publish(OtherEvent{});
	bus.Publish(OtherEvent{});
	if (calls != std::vector<int>{ 2, 3, 40, 1, 2 }) { return 4; }
	EventBus nested{};
	std::vector<int> nested_calls{};
	nested.Subscribe<TestEvent>([&nested, &nested_calls, count = 0](const TestEvent& Event) mutable {
		nested_calls.push_back(++count * 10 + Event.Value);
		if (Event.Value == 1) { nested.Publish(TestEvent{ 2 }); }
	});
	nested.Subscribe<TestEvent>([&nested_calls](const TestEvent& Event) { nested_calls.push_back(100 + Event.Value); });
	nested.Publish(TestEvent{ 1 });
	if (nested_calls != std::vector<int>{ 11, 22, 102, 101 }) { return 5; }
	// ハンドラが例外を送出した場合、配信はそこで中断して例外が呼び出し元へ伝播し、
	// この例では残りのハンドラはその回だけ呼ばれず、次回は両方呼ばれる.
	{
		EventBus throwing{};
		std::vector<int> throwing_calls{};
		throwing.Subscribe<TestEvent>([&throwing_calls](const TestEvent& Event) {
			throwing_calls.push_back(Event.Value);
			if (Event.Value == 1) { throw std::runtime_error{ "handler" }; }
		});
		throwing.Subscribe<TestEvent>([&throwing_calls](const TestEvent& Event) { throwing_calls.push_back(Event.Value + 1); });
		try {
			throwing.Publish(TestEvent{ 1 });
			return 6;
		} catch (const std::runtime_error&) { }
		if (throwing_calls != std::vector<int>{ 1 }) { return 7; }
		throwing.Publish(TestEvent{ 3 });
		if (throwing_calls != std::vector<int>{ 1, 3, 4 }) { return 8; }
	}
	// UnsubscribeAll 後はハンドラ本体も破棄される.
	{
		EventBus lifetime{};
		auto sentinel = std::make_shared<int>(0);
		const std::weak_ptr<int> watch{ sentinel };
		lifetime.Subscribe<TestEvent>([captured = std::move(sentinel)](const TestEvent&) {});
		if (watch.expired()) { return 9; }
		lifetime.UnsubscribeAll<TestEvent>();
		if (!watch.expired()) { return 10; }
	}
	return 0;
}
