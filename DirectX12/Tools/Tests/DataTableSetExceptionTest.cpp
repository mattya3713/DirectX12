#include <stdexcept>
#include "99_Utility/Data/DataTable.h"

struct Item {
	int Value{};
	static inline bool Fail{};
	Item& operator=(const Item& Other) {
		Value = Other.Value;
		if (Fail) { throw std::runtime_error("injected failure"); }
		return *this;
	}
};

int main()
{
	DataTable<Item> table{};
	Item value{};
	value.Value = 4;
	Item::Fail = true;
	try { table.Set("new", value); return 1; }
	catch (const std::runtime_error&) {}
	if (table.Contains("new") || table.GetSize() != 0) { return 2; }
	Item::Fail = false;
	table.Set("existing", value);
	value.Value = 8;
	Item::Fail = true;
	try { table.Set("existing", value); return 3; }
	catch (const std::runtime_error&) {}
	if (!table.Find("existing") || table.Find("existing")->Value != 8 || table.GetSize() != 1) { return 4; }
	Item::Fail = false;
	table.Set("new", value);
	if (!table.Find("new") || table.Find("new")->Value != 8 || table.GetSize() != 2) { return 5; }
	return 0;
}
