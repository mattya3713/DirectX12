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
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : JSON形式の名前付きデータテーブル.
**********************************************************************************/

// Tはデフォルト構築とfrom_json/to_jsonに対応させる.
// 配列形式と名前付きオブジェクトを読み込み、保存は配列形式に揃える.
template<typename T>
class DataTable final
{
public:
	explicit DataTable(std::string KeyField = "Name")
		: m_KeyField	{ std::move(KeyField) }
		, m_Entries		{ }
	{
	}

	DataTable(const DataTable&)            = delete;
	DataTable& operator=(const DataTable&) = delete;
	DataTable(DataTable&&)                 = default;
	DataTable& operator=(DataTable&&)      = default;

	// ファイルを開けなければ現在のテーブルを残す.
	bool Load(const std::filesystem::path& Path)
	{
		std::ifstream file{ Path };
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

	// 配列形式で保存.
	bool Save(const std::filesystem::path& Path) const
	{
		nlohmann::json array = nlohmann::json::array();
		for (const auto& [key, value] : m_Entries)
		{
			nlohmann::json entry = value;
			entry[m_KeyField]        = key; // 変換側が省略したキーも書き出す.
			array.push_back(std::move(entry));
		}

		// 保存先を開く前に変換し、変換例外時に既存ファイルを切り詰めない.
		const std::string text{ array.dump(2) };

		std::ofstream file{ Path };
		if (!file) { return false; }
		file << text;
		file.close();
		return !file.fail();
	}

	// キーが存在するか.
	bool Contains(const std::string& Key) const noexcept
	{
		return m_Entries.find(Key) != m_Entries.end();
	}

	// 見つからなければnullptr.
	const T* Find(const std::string& Key) const noexcept
	{
		const auto it{ m_Entries.find(Key) };
		return (it != m_Entries.end()) ? &it->second : nullptr;
	}

	// データを取得. キー欠落はassertで検出し、無効時は既定値を返す.
	const T& Get(const std::string& Key) const
	{
		static const T default_value{};
		const auto it{ m_Entries.find(Key) };
		if (it == m_Entries.end())
		{
			assert(false && "DataTable: 指定キーが存在しません");
			return default_value;
		}
		return it->second;
	}

	/**********************************************************
	* @brief     : 名前付きデータを設定する.
	*            : 代入失敗時、新規項目は削除し、既存項目は変更される場合がある.
	* @param[in] : Key   データのキー.
	* @param[in] : Value 設定するデータ.
	**********************************************************/
	void Set(const std::string& Key, const T& Value)
	{
		// 新規項目への代入に失敗したら挿入を取り消す.
		const auto [it, inserted]{ m_Entries.try_emplace(Key) };
		try {
			it->second = Value;
		}
		catch (...) {
			if (inserted) { m_Entries.erase(it); }
			throw;
		}
	}

	// キーに対応するデータを削除.
	void Remove(const std::string& Key)
	{
		m_Entries.erase(Key);
	}

	// データ数の取得.
	size_t GetSize() const noexcept { return m_Entries.size(); }
	void Clear() noexcept { m_Entries.clear(); }

	auto begin() noexcept { return m_Entries.begin(); }
	auto end() noexcept { return m_Entries.end(); }
	auto begin() const noexcept { return m_Entries.cbegin(); }
	auto end() const noexcept { return m_Entries.cend(); }

private:
	// JSONからデータを読み取る.
	bool Parse(const nlohmann::json& Root)
	{
		try {
			if (Root.is_array())
			{
				for (const nlohmann::json& entry : Root)
				{
					if (!entry.is_object() || !entry.contains(m_KeyField)) { continue; }
					const std::string key{ entry.at(m_KeyField).get<std::string>() };
					if (key.empty()) { continue; }
					m_Entries[key] = entry.get<T>();
				}
				return true;
			}

			if (Root.is_object())
			{
				for (auto it{ Root.begin() }; it != Root.end(); ++it)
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
		catch (...) {
			m_Entries.clear(); // 他の例外でも部分構築の状態を残さない.
			throw;
		}

		return false;
	}

private:
	std::string m_KeyField; // 配列形式のキーフィールド.

	std::unordered_map<std::string, T> m_Entries; // 名前→データ.
};
