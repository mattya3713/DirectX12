#include <cassert>
#include <memory>
#include <typeinfo>
#include <vector>

#include "99_Utility/Buffer/Any.h"

int main()
{
	Any empty {};
	bool threw {};
	try { (void)empty.Get<int>(); }
	catch (const std::bad_cast&) { threw = true; }
	assert(threw);
	threw = false;
	try { (void)empty.GetPtr<int>(); }
	catch (const std::bad_cast&) { threw = true; }
	assert(threw);
	threw = false;
	try { (void)empty.GetUniquePtr<int>(); }
	catch (const std::bad_cast&) { threw = true; }
	assert(threw);
	threw = false;
	try { (void)empty.GetVector<int>(); }
	catch (const std::bad_cast&) { threw = true; }
	assert(threw);

	Any value { 42 };
	Any value_copy { value };
	assert(value_copy.Get<int>() == 42);
	assert(value_copy.Get<const int>() == 42);
	value_copy.Get<int>() = 7;
	assert(value.Get<int>() == 42);
	Any assigned {};
	assigned = value;
	assert(assigned.Get<int>() == 42);
	assigned = assigned;
	assert(assigned.Get<int>() == 42);
	assigned = empty;
	assert(assigned.IsNull());
	Any implicit = 12;
	assert(implicit.Get<int>() == 12);
	int number { 3 };
	Any pointer { &number };
	assert(pointer.GetPtr<int>() == &number);
	threw = false;
	try { (void)pointer.Get<int*>(); }
	catch (const std::bad_cast&) { threw = true; }
	assert(threw);

	Any null_unique { std::unique_ptr<int> {} };
	Any null_copy { null_unique };
	assert(!null_copy.GetUniquePtr<int>());
	std::vector<std::unique_ptr<int>> items {};
	items.push_back(std::make_unique<int>(9));
	items.push_back(nullptr);
	Any vector_any { std::move(items) };
	Any vector_copy { vector_any };
	auto& copied = vector_copy.GetVector<int>();
	assert(copied.size() == 2 && *copied[0] == 9 && !copied[1]);
	*copied[0] = 10;
	assert(*vector_any.GetVector<int>()[0] == 9);
}
