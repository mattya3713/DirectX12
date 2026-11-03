#include "SaveLoadManager.h"

#include "ISerializable.h"

#include <fstream>
#include <Windows.h>

namespace {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/04.
	* @brief     : 保存用の一時ファイルを管理する.
	**********************************************************************************/
	struct TemporaryFile final
	{
		TemporaryFile() : Handle{ INVALID_HANDLE_VALUE }, Path{ }, Moved{ false } {}
		TemporaryFile(const TemporaryFile&) = delete;
		TemporaryFile& operator=(const TemporaryFile&) = delete;

		HANDLE Handle;              // 一時ファイルのハンドル.
		std::filesystem::path Path; // 一時ファイルのパス.
		bool Moved;                // 保存先へ移動済みか.

		~TemporaryFile()
		{
			if (Handle != INVALID_HANDLE_VALUE) { CloseHandle(Handle); }
			if (!Moved && !Path.empty()) { DeleteFileW(Path.c_str()); }
		}
	};

	// ルートオブジェクトを読み込む(ファイル無し・空・壊れ・非オブジェクトは空オブジェクト扱い).
	nlohmann::json LoadRoot(const std::filesystem::path& FilePath)
	{
		std::ifstream file{ FilePath };
		if (!file) { return nlohmann::json::object(); }

		try
		{
			nlohmann::json parsed{};
			file >> parsed;
			return parsed.is_object() ? parsed : nlohmann::json::object();
		}
		catch (const nlohmann::json::parse_error&)
		{
			return nlohmann::json::object();
		}
	}

	/**********************************************************
	* @brief     : ルートオブジェクトを書き込む.
	* @param[in] : FilePath 保存先.
	* @param[in] : Root     保存するJSON.
	* @return    : 保存に成功したらtrue.
	**********************************************************/
	bool SaveRoot(const std::filesystem::path& FilePath, const nlohmann::json& Root)
	{
		const std::string serialized{ Root.dump(2) + "\r\n" };
		const std::filesystem::path directory{ FilePath.has_parent_path() ? FilePath.parent_path() : std::filesystem::path{ L"." } };
		const auto prefix{ L".senzan_save_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(GetTickCount64()) + L"_" };
		TemporaryFile temp{};
		for (unsigned int attempt{ 0 }; attempt < 100; ++attempt)
		{
			temp.Path = directory / (prefix + std::to_wstring(attempt) + L".tmp");
			temp.Handle = CreateFileW(temp.Path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (temp.Handle != INVALID_HANDLE_VALUE) { break; }
			const DWORD error{ GetLastError() };
			temp.Path.clear();
			if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) { return false; }
		}
		if (temp.Handle == INVALID_HANDLE_VALUE) { return false; }

		std::size_t offset{ 0 };
		while (offset < serialized.size())
		{
			const std::size_t remaining{ serialized.size() - offset };
			const DWORD requested{ static_cast<DWORD>(remaining > 1048576 ? 1048576 : remaining) };
			DWORD written{ 0 };
			if (!WriteFile(temp.Handle, serialized.data() + offset, requested, &written, nullptr) || written == 0) { return false; }
			offset += written;
		}
		if (!FlushFileBuffers(temp.Handle)) { return false; }
		const bool closed{ CloseHandle(temp.Handle) != 0 };
		temp.Handle = INVALID_HANDLE_VALUE;
		if (!closed) { return false; }
		if (!MoveFileExW(temp.Path.c_str(), FilePath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { return false; }
		temp.Moved = true;
		return true;
	}

} // namespace

// 指定キーのオブジェクトJSONを、既存ファイルの他キーを保持したまま書き込む.
bool SaveLoadManager::Save(const std::filesystem::path& FilePath, const std::string& Key, const ISerializable& Object)
{
	if (Key.empty()) { return false; }

	nlohmann::json root = LoadRoot(FilePath);
	root[Key] = Object.Serialize();
	return SaveRoot(FilePath, root);
}

// 指定キーのデータを読み込んでDeserializeする.
bool SaveLoadManager::Load(const std::filesystem::path& FilePath, const std::string& Key, ISerializable& Object)
{
	if (Key.empty()) { return false; }

	const nlohmann::json root = LoadRoot(FilePath);
	if (!root.contains(Key) || !root[Key].is_object()) { return false; }

	Object.Deserialize(root[Key]);
	return true;
}

// 複数オブジェクトを1ファイルへまとめて保存する.
bool SaveLoadManager::SaveAll(const std::filesystem::path& FilePath, const std::map<std::string, const ISerializable*>& Objects)
{
	nlohmann::json root = LoadRoot(FilePath);

	for (const auto& [key, object] : Objects)
	{
		if (key.empty() || object == nullptr) { continue; }
		root[key] = object->Serialize();
	}

	return SaveRoot(FilePath, root);
}

// 複数オブジェクトを1ファイルからまとめて読み込む.
bool SaveLoadManager::LoadAll(const std::filesystem::path& FilePath, const std::map<std::string, ISerializable*>& Objects)
{
	const nlohmann::json root = LoadRoot(FilePath);
	if (root.empty()) { return false; }

	bool all_found{ true };
	for (const auto& [key, object] : Objects)
	{
		if (object == nullptr) { continue; }
		if (!root.contains(key) || !root[key].is_object()) { all_found = false; continue; }
		object->Deserialize(root[key]);
	}

	return all_found;
}
