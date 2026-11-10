#pragma once

#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>

#include "json/json.hpp"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : ユーザー設定をJSONで保存・読み込みする.
**********************************************************************************/

class SettingsManager final
{
public:
	static constexpr const char* DEFAULT_PATH = "Data\\Json\\Settings.json";

public:
	SettingsManager()
		: m_Values	{ }
		, m_Path	{ DEFAULT_PATH }
	{
	}

	SettingsManager(const SettingsManager&)            = delete;
	SettingsManager& operator=(const SettingsManager&) = delete;

	static SettingsManager& Instance()
	{
		static SettingsManager instance;
		return instance;
	}

	// 設定を読み込む。ファイルがない場合はfalseを返す.
	bool Load(const std::filesystem::path& Path = DEFAULT_PATH)
	{
		std::ifstream file(Path);
		if (!file) { return false; }

		try {
			nlohmann::json root{};
			file >> root;
			if (!root.is_object()) { return false; }

			// 読み込みが完了してから設定と保存先を反映する.
			std::unordered_map<std::string, nlohmann::json> values{};
			for (auto it = root.begin(); it != root.end(); ++it)
			{
				values[it.key()] = it.value();
			}
			std::filesystem::path path{ Path };
			m_Values.swap(values);
			m_Path.swap(path);
			return true;
		}
		catch (const nlohmann::json::exception&) {
			return false; // JSONエラー.
		}
	}

	// 全設定を書き戻す.
	bool Save(const std::filesystem::path& Path = "") const
	{
		const std::filesystem::path path = Path.empty() ? m_Path : Path;
		if (path.empty()) { return false; }

		nlohmann::json root = nlohmann::json::object();
		for (const auto& [key, value] : m_Values)
		{
			root[key] = value;
		}

		// 文字列化に失敗した場合は既存ファイルを開かない.
		const std::string dumped = root.dump(2);

		std::ofstream file(path);
		if (!file) { return false; }
		file << dumped;
		file.close();
		return file.good();
	}

	// 設定値の設定.
	/**********************************************************
	* @brief     : 設定値を取得する.
	* @param[in] : Key          設定キー.
	* @param[in] : DefaultValue 未設定・型不一致時の既定値.
	* @return    : 設定値または既定値.
	**********************************************************/
	template<typename T>
	T Get(const std::string& Key, const T& DefaultValue) const
	{
		const auto it = m_Values.find(Key);
		if (it == m_Values.end()) { return DefaultValue; }
		try {
			return it->second.get<T>();
		}
		catch (const nlohmann::json::exception&) {
			return DefaultValue;
		}
	}

	/**********************************************************
	* @brief     : 値を設定する.
	* @param[in] : Key   設定キー.
	* @param[in] : Value 設定する値.
	**********************************************************/
	template<typename T>
	void Set(const std::string& Key, const T& Value)
	{
		m_Values[Key] = Value;
	}

	// 設定キーが存在するか.
	bool Contains(const std::string& Key) const noexcept
	{
		return m_Values.find(Key) != m_Values.end();
	}

private:
	std::unordered_map<std::string, nlohmann::json> m_Values; // 設定値.
	std::filesystem::path m_Path; // 保存先.
};
