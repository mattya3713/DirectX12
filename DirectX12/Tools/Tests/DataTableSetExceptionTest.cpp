#include <stdexcept>
#include "99_Utility/Data/DataTable.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/10.
* @brief     : 代入途中の失敗を再現するテスト用データ.
**********************************************************************************/
struct Item final
{
	Item& operator=(const Item& Other)
	{
		Value = Other.Value;
		if (s_IsFail) { throw std::runtime_error("injected failure"); }
		return *this;
	}

	int Value{}; // 設定する値.
	static inline bool s_IsFail{}; // 代入時に失敗させるか.
};

int main()
{
	DataTable<Item> table{};
	Item value{};
	value.Value = 4;
	Item::s_IsFail = true;
	try { table.Set("new", value); return 1; }
	catch (const std::runtime_error&) {}
	if (table.Contains("new") || table.GetSize() != 0) { return 2; }
	Item::s_IsFail = false;
	table.Set("existing", value);
	value.Value = 8;
	Item::s_IsFail = true;
	try { table.Set("existing", value); return 3; }
	catch (const std::runtime_error&) {}
	if (!table.Find("existing") || table.Find("existing")->Value != 8 || table.GetSize() != 1) { return 4; }
	Item::s_IsFail = false;
	table.Set("new", value);
	if (!table.Find("new") || table.Find("new")->Value != 8 || table.GetSize() != 2) { return 5; }
	return 0;
}
