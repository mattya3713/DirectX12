#include "FileManager.h"

#include <fstream>
#include <system_error>
#include "JsonFileWriter.h"
#include "99_Utility/String/String.h"

// JSONファイルを読み込む.
nlohmann::json FileManager::JsonLoad(const std::filesystem::path& FilePath)
{
	nlohmann::json out{};
	std::error_code error{};

	if (!std::filesystem::exists(FilePath, error) || error)
	{
		return out;
	}
	const auto size{ std::filesystem::file_size(FilePath, error) };
	if (error || size == 0) { return out; }

	std::ifstream file{ FilePath };
	if (!file.is_open())
	{
		const std::wstring w_message = MyString::StringToWString(FilePath.string() + "が開けませんでした。");
		_ASSERT_EXPR(false, w_message.c_str());
		return out;
	}

	// 構文エラーはデバッグ時に通知し、空のJSONを返す.
	try
	{
		file >> out;
	}
	catch (const nlohmann::json::parse_error& Error)
	{
		const std::wstring w_message = MyString::StringToWString(FilePath.string() + ": " + Error.what());
		_ASSERT_EXPR(false, w_message.c_str());
		return nlohmann::json{};
	}

	// パースに失敗した破棄状態も空として扱う.
	if (out.is_discarded()) { return nlohmann::json{}; }
	return out;
}

// JSONファイルへ保存する.
bool FileManager::JsonSave(const std::filesystem::path& FilePath, const nlohmann::json& JsonData)
{
	return JsonFileWriter::Write(FilePath, JsonData);
}
