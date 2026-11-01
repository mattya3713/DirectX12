#pragma once

#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "json/json.hpp"

/**********************************************************************************
* @author    : 朱雀 (Suzaku / 閃斬 Production Loop Coder).
* @date      : 2026/08/23.
* @brief     : JSON形式の名前付きデータテーブル.
**********************************************************************************/

// Tはデフォルト構築とfrom_json/to_jsonに対応させる.
// 配列形式と名前付きオブジェクトを読み込み、保存は配列形式に揃える.
template<typename T>
class DataTable final
{
public:
	explicit DataTable(std::string KeyField = "Name") noexcept
		: m_KeyField(std::move(KeyField))
	{
	}

	DataTable(const DataTable&)            = delete;
	DataTable& operator=(const DataTable&) = delete;
	DataTable(DataTable&&)                 = default;
	DataTable& operator=(DataTable&&)      = default;

	// ファイル未取得・JSON構文エラーでは現在のテーブルを残す.
	bool Load(const std::filesystem::path& Path)
	{
		std::ifstream file(Path);
		if (!file) { return false; }

		nlohmann::json root{};
		try {
			file >> root;
		}
		catch (const nlohmann::json::exception&) {
			return false;
		}

		m_Entries.clear();
		return Parse(root);
	}

	bool Save(const std::filesystem::path& Path) const
	{
		nlohmann::json array = nlohmann::json::array();
		for (const auto& [key, value] : m_Entries)
		{
			nlohmann::json entry = value;
			entry[m_KeyField]        = key; // 変換側が省略したキーも書き出す.
			array.push_back(std::move(entry));
		}

		std::ofstream file(Path);
		if (!file) { return false; }
		file << array.dump(2);
		return true;
	}

	bool Contains(const std::string& Key) const noexcept
	{
		return m_Entries.find(Key) != m_Entries.end();
	}

	// 見つからなければnullptr.
	const T* Find(const std::string& Key) const noexcept
	{
		const auto it = m_Entries.find(Key);
		return (it != m_Entries.end()) ? &it->second : nullptr;
	}

	// キー欠落はassertで検出し、assert無効時は既定値を返す.
	const T& Get(const std::string& Key) const
	{
		static const T default_value{};
		const auto it = m_Entries.find(Key);
		if (it == m_Entries.end())
		{
			assert(false && "DataTable: 指定キーが存在しません");
			return default_value;
		}
		return it->second;
	}

	void Set(const std::string& Key, const T& Value)
	{
		m_Entries[Key] = Value;
	}

	void Remove(const std::string& Key)
	{
		m_Entries.erase(Key);
	}

	size_t Size() const noexcept { return m_Entries.size(); }
	void Clear() noexcept { m_Entries.clear(); }

	auto begin() noexcept { return m_Entries.begin(); }
	auto end() noexcept { return m_Entries.end(); }
	auto begin() const noexcept { return m_Entries.cbegin(); }
	auto end() const noexcept { return m_Entries.cend(); }

private:
	bool Parse(const nlohmann::json& Root)
	{
		try {
			if (Root.is_array())
			{
				for (const nlohmann::json& entry : Root)
				{
					if (!entry.is_object() || !entry.contains(m_KeyField)) { continue; }
					const std::string key = entry.at(m_KeyField).get<std::string>();
					if (key.empty()) { continue; }
					m_Entries[key] = entry.get<T>();
				}
				return true;
			}

			if (Root.is_object())
			{
				for (auto it = Root.begin(); it != Root.end(); ++it)
				{
					m_Entries[it.key()] = it.value().get<T>();
				}
				return true;
			}
		}
		catch (const nlohmann::json::exception&) {
			m_Entries.clear(); // 変換失敗時は部分構築の状態を残さない.
			return false;
		}

		return false;
	}

private:
	std::string                      m_KeyField; // 配列形式のとき、このフィールドをキーとして使う.
	std::unordered_map<std::string, T> m_Entries; // 名前→データ.
};
