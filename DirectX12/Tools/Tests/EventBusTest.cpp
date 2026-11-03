#include "99_Utility/Event/EventBus.h"

#include <vector>

struct TestEvent final { int Value; };
struct OtherEvent final {};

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
	return 0;
}
