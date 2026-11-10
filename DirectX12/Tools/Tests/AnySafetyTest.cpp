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
	if (!threw) { return 1; }
	threw = false;
	try { (void)empty.GetPtr<int>(); }
	catch (const std::bad_cast&) { threw = true; }
	if (!threw) { return 2; }
	threw = false;
	try { (void)empty.GetUniquePtr<int>(); }
	catch (const std::bad_cast&) { threw = true; }
	if (!threw) { return 3; }
	threw = false;
	try { (void)empty.GetVector<int>(); }
	catch (const std::bad_cast&) { threw = true; }
	if (!threw) { return 4; }

	Any value { 42 };
	Any value_copy { value };
	if (!(value_copy.Get<int>() == 42)) { return 5; }
	if (!(value_copy.Get<const int>() == 42)) { return 6; }
	value_copy.Get<int>() = 7;
	if (!(value.Get<int>() == 42)) { return 7; }
	Any assigned {};
	assigned = value;
	if (!(assigned.Get<int>() == 42)) { return 8; }
	assigned = assigned;
	if (!(assigned.Get<int>() == 42)) { return 9; }
	assigned = empty;
	if (!(assigned.IsNull())) { return 10; }
	Any implicit = 12;
	if (!(implicit.Get<int>() == 12)) { return 11; }
	int number { 3 };
	Any pointer { &number };
	if (!(pointer.GetPtr<int>() == &number)) { return 12; }
	threw = false;
	try { (void)pointer.Get<int*>(); }
	catch (const std::bad_cast&) { threw = true; }
	if (!threw) { return 13; }

	Any null_unique { std::unique_ptr<int> {} };
	Any null_copy { null_unique };
	if (null_copy.GetUniquePtr<int>()) { return 14; }
	std::vector<std::unique_ptr<int>> items {};
	items.push_back(std::make_unique<int>(9));
	items.push_back(nullptr);
	Any vector_any { std::move(items) };
	Any vector_copy { vector_any };
	auto& copied = vector_copy.GetVector<int>();
	if (!(copied.size() == 2 && copied[0] && *copied[0] == 9 && !copied[1])) { return 15; }
	*copied[0] = 10;
	if (!(*vector_any.GetVector<int>()[0] == 9)) { return 16; }
	return 0;
}
