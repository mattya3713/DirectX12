#pragma once

#include <filesystem>
#include <map>
#include <string>

#include "ISerializable.h"

/**********************************************************************************
* @date      : 2026-08-23.
* @brief     : JSONファイルへの保存・読込.
**********************************************************************************/

// ルートは {"キー名": {...}}. 保存対象以外のキーは残す.
class SaveLoadManager
{
public:
	static bool Save(const std::filesystem::path& FilePath, const std::string& Key, const ISerializable& Object);

	// ファイル・キーが無い場合はfalse.
	static bool Load(const std::filesystem::path& FilePath, const std::string& Key, ISerializable& Object);

	static bool SaveAll(const std::filesystem::path& FilePath, const std::map<std::string, const ISerializable*>& Objects);

	// 欠落キーがあればfalse. 見つかったキーの読込は続ける.
	static bool LoadAll(const std::filesystem::path& FilePath, const std::map<std::string, ISerializable*>& Objects);
};
