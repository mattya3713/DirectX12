#include "99_Utility/Settings/SettingsManager.h"

#include <iterator>

int wmain(int argc, wchar_t** argv)
{
	if (argc != 2) { return 1; }
	const std::filesystem::path directory{ argv[1] };
	const std::filesystem::path output{ directory / L"settings-save-test.json" };
	std::error_code error{};
	if (!std::filesystem::is_directory(directory, error) || error ||
		std::filesystem::exists(output, error) || error) { return 2; }

	SettingsManager settings{};
	settings.Set("speed", 2.5f);
	if (settings.Save(directory) || !settings.Save(output)) { return 3; }
	SettingsManager loaded{};
	if (!loaded.Load(output) || loaded.Get<float>("speed", 0.0f) != 2.5f) { return 4; }

	std::ifstream before_file{ output, std::ios::binary };
	const std::string before{ std::istreambuf_iterator<char>{ before_file }, {} };
	before_file.close();
	settings.Set("invalid", std::string(1, static_cast<char>(0xff)));
	try { settings.Save(output); return 5; }
	catch (const nlohmann::json::exception&) {}
	std::ifstream after_file{ output, std::ios::binary };
	const std::string after{ std::istreambuf_iterator<char>{ after_file }, {} };
	if (before.empty() || after != before) { return 6; }
	return 0;
}
