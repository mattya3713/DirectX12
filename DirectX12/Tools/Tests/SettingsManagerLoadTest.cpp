#include "99_Utility/Settings/SettingsManager.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

using SettingsValues = std::unordered_map<std::string, nlohmann::json>;
static_assert(noexcept(std::declval<SettingsValues&>().swap(std::declval<SettingsValues&>())));
static_assert(noexcept(std::declval<std::filesystem::path&>().swap(std::declval<std::filesystem::path&>())));

namespace
{
	bool WriteTextFile(const std::filesystem::path& Path, const std::string& Text)
	{
		std::ofstream file(Path);
		if (!file) { return false; }
		file << Text;
		return file.good();
	}

	bool ReadTextFile(const std::filesystem::path& Path, std::string& Text)
	{
		std::ifstream file(Path);
		if (!file) { return false; }
		Text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		return file.good() || file.eof();
	}

	bool IsEmptyDirectory(const std::filesystem::path& Directory)
	{
		std::error_code error{};
		if (!std::filesystem::is_directory(Directory, error) || error) { return false; }
		std::filesystem::directory_iterator it{ Directory, error };
		if (error) { return false; }
		return it == std::filesystem::directory_iterator{};
	}
}

int wmain(int argc, wchar_t** argv)
{
	if (argc != 2) { return 1; }
	const std::filesystem::path directory{ argv[1] };
	if (!IsEmptyDirectory(directory)) { return 2; }

	const std::filesystem::path validPath{ directory / L"settings-valid.json" };
	const std::filesystem::path brokenPath{ directory / L"settings-broken.json" };
	const std::filesystem::path arrayPath{ directory / L"settings-array.json" };

	if (!WriteTextFile(validPath, "{ \"volume\": 3, \"name\": \"test\" }")) { return 3; }
	if (!WriteTextFile(brokenPath, "{ \"volume\": ")) { return 4; }
	if (!WriteTextFile(arrayPath, "[ 1, 2, 3 ]")) { return 5; }

	SettingsManager& settings = SettingsManager::Instance();

	// 正常系: JSONオブジェクトを読み込める.
	if (!settings.Load(validPath)) { return 6; }
	if (!settings.Contains("volume") || settings.Get<int>("volume", 0) != 3) { return 7; }
	if (settings.Get<std::string>("name", "") != "test") { return 8; }

	// 以降の失敗系で既存値が残ることを確認するための追加値.
	settings.Set("extra", 42);

	// 不正JSON: falseを返し、既存値と保存先を保持する.
	// Debugでは同梱JSONライブラリが構文エラー時にアサートする.
#if !defined(_DEBUG)
	if (settings.Load(brokenPath)) { return 9; }
	if (!settings.Contains("volume") || settings.Get<int>("volume", 0) != 3) { return 10; }
	if (!settings.Contains("extra") || settings.Get<int>("extra", 0) != 42) { return 11; }
#endif

	// JSON配列: falseを返し、既存値と保存先を保持する.
	if (settings.Load(arrayPath)) { return 12; }
	if (!settings.Contains("volume") || settings.Get<int>("volume", 0) != 3) { return 13; }
	if (!settings.Contains("extra") || settings.Get<int>("extra", 0) != 42) { return 14; }

	// 保存先が失敗前のパスのままか: 引数なしSaveはvalidPathへ書き戻す.
	if (!settings.Save()) { return 15; }
	std::string saved{};
	if (!ReadTextFile(validPath, saved)) { return 16; }
	if (saved.find("\"volume\"") == std::string::npos ||
		saved.find("\"extra\"") == std::string::npos ||
		saved.find("42") == std::string::npos) { return 17; }

	return 0;
}
