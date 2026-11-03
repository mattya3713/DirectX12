#pragma once

#include <filesystem>
#include <map>
#include <string>

#include "ISerializable.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026-08-23.
* @brief     : JSONファイルへの保存・読込.
**********************************************************************************/

// ルートは {"キー名": {...}}. 保存対象以外のキーは残す.
class SaveLoadManager final
{
public:
	/**********************************************************
	* @brief     : 指定キーに保存する.
	* @param[in] : FilePath 保存先.
	* @param[in] : Key      保存するキー.
	* @param[in] : Object   保存対象.
	* @return    : 保存に成功したらtrue.
	**********************************************************/
	static bool Save(const std::filesystem::path& FilePath, const std::string& Key, const ISerializable& Object);

	/**********************************************************
	* @brief        : 指定キーから復元する.
	* @param[in]    : FilePath 読込元.
	* @param[in]    : Key      読み込むキー.
	* @param[in,out]: Object   復元先.
	* @return       : ファイルとキーが存在し、復元できたらtrue.
	**********************************************************/
	static bool Load(const std::filesystem::path& FilePath, const std::string& Key, ISerializable& Object);

	/**********************************************************
	* @brief     : 複数のオブジェクトを保存する.
	* @param[in] : FilePath 保存先.
	* @param[in] : Objects  キーと保存対象.
	* @return    : 保存に成功したらtrue.
	**********************************************************/
	static bool SaveAll(const std::filesystem::path& FilePath, const std::map<std::string, const ISerializable*>& Objects);

	/**********************************************************
	* @brief        : 複数のオブジェクトを復元する.
	* @param[in]    : FilePath 読込元.
	* @param[in,out]: Objects  キーと復元先.
	* @return       : 対象キーが全て存在し、復元できたらtrue.
	**********************************************************/
	static bool LoadAll(const std::filesystem::path& FilePath, const std::map<std::string, ISerializable*>& Objects);
};
