#include "99_Utility/HashedString/HashedString.h"

#include <unordered_map>

constexpr HashedString EMPTY{ "" };
constexpr HashedString HELLO{ "hello" };
static_assert(EMPTY.GetHash() == 2166136261u);
static_assert(HELLO.GetHash() == 0x4f9f2cabu);
static_assert(HELLO == HashedString{ "hello" });
static_assert(HELLO != EMPTY);

int main()
{
	std::unordered_map<HashedString, int> values{};
	values.emplace(HELLO, 42);
	if (values.at(HashedString{ "hello" }) != 42) { return 1; }
#if _DEBUG
	if (HELLO.GetDebugString() != "hello") { return 2; }
#endif
	return 0;
}
