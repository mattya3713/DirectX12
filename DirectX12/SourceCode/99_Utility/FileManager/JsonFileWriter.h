#pragma once

#include <filesystem>
#include <string>
#include <Windows.h>

#include "json/json.hpp"

namespace JsonFileWriter {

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

	/**********************************************************
	* @brief     : JSONを一時ファイル経由で保存する.
	* @param[in] : FilePath 保存先.
	* @param[in] : Root     保存するJSON.
	* @return    : 保存に成功したらtrue.
	**********************************************************/
	inline bool Write(const std::filesystem::path& FilePath, const nlohmann::json& Root)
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
} // namespace JsonFileWriter
