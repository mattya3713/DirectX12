#include "99_Utility/Data/DataTable.h"

struct TestRecord
{
	int Value{};
};

void from_json(const nlohmann::json& Data, TestRecord& Record)
{
	Record.Value = Data.at("Value").get<int>();
}

void to_json(nlohmann::json& Data, const TestRecord& Record)
{
	Data = nlohmann::json{ { "Value", Record.Value } };
}

int wmain(int argc, wchar_t** argv)
{
	if (argc != 2) { return 1; }
	const std::filesystem::path directory{ argv[1] };
	const std::filesystem::path output{ directory / L"data-table-save-test.json" };
	std::error_code error{};
	if (!std::filesystem::is_directory(directory, error) || error ||
		std::filesystem::exists(output, error) || error) { return 2; }

	DataTable<TestRecord> table{};
	table.Set("one", TestRecord{ 7 });
	if (table.Save(directory) || !table.Save(output)) { return 3; }
	DataTable<TestRecord> loaded{};
	if (!loaded.Load(output) || !loaded.Find("one") || loaded.Find("one")->Value != 7) { return 4; }

	// 変換に失敗しても保存済みのファイルは残る.
	table.Set(std::string(1, static_cast<char>(0xff)), TestRecord{ 9 });
	bool threw{ false };
	try { (void)table.Save(output); }
	catch (const nlohmann::json::exception&) { threw = true; }
	if (!threw) { return 5; }
	DataTable<TestRecord> reloaded{};
	if (!reloaded.Load(output) || !reloaded.Find("one") || reloaded.Find("one")->Value != 7) { return 6; }
	return 0;
}
