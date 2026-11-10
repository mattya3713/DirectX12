#include <filesystem>
#include <fstream>
#include <stdexcept>
#include "99_Utility/Data/DataTable.h"

struct Record { int Value{}; };
void from_json(const nlohmann::json& Data, Record& Out)
{
	Out.Value = Data.at("Value").get<int>();
	if (Out.Value == 2) { throw std::runtime_error("injected conversion failure"); }
}

int wmain(int argc, wchar_t** argv)
{
	if (argc != 2) { return 1; }
	const std::filesystem::path file{ std::filesystem::path{ argv[1] } / L"parse-test.json" };
	if (std::filesystem::exists(file)) { return 2; }
	{
		std::ofstream output{ file };
		output << R"([{"Name":"one","Value":1},{"Name":"two","Value":2}])";
		if (!output) { return 3; }
	}
	DataTable<Record> table{};
	try { (void)table.Load(file); return 4; }
	catch (const std::runtime_error&) {}
	if (table.GetSize() != 0) { return 5; }
	{
		std::ofstream output{ file };
		output << R"([{"Name":"one","Value":1},{"Name":"two","Value":"bad"}])";
		if (!output) { return 6; }
	}
	if (table.Load(file) || table.GetSize() != 0) { return 7; }
	{
		std::ofstream output{ file };
		output << R"([{"Name":"one","Value":1}])";
		if (!output) { return 8; }
	}
	if (!table.Load(file) || !table.Find("one") || table.Find("one")->Value != 1) { return 9; }
	std::filesystem::remove(file);
	return 0;
}
