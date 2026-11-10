#pragma once

#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <utility>

#include "json/json.hpp"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 言語ごとの翻訳文字列を読み込み、キーから取得する.
**********************************************************************************/

class LocalizationTable final
{
public:
	static constexpr const char* LOCALIZATION_DIR = "Data\\Json\\Localization";
	static constexpr const char* DEFAULT_LANGUAGE = "ja";

	LocalizationTable()
		: m_Language	{ DEFAULT_LANGUAGE }
		, m_Strings		{ }
		, m_MissCache	{ }
	{
	}

	LocalizationTable(const LocalizationTable&)            = delete;
	LocalizationTable& operator=(const LocalizationTable&) = delete;

	static LocalizationTable& Instance()
	{
		static LocalizationTable instance;
		return instance;
	}

	// 言語の設定.
	const std::string& GetLanguage() const noexcept { return m_Language; }

	// 現在言語を設定し、対応するJSONを読み込む(ファイルが無くても現状維持).
	void SetLanguage(const std::string& Language)
	{
		if (Language.empty()) { return; }

		std::unordered_map<std::string, std::string> loaded{};
		if (!ReadLanguageFile(Language, loaded)) { return; } // 失敗時は現言語のまま.

		m_Language = Language;
		m_Strings  = std::move(loaded);
	}

	// 現在言語の文字列を取得する(未登録キーはキーそのものを返す).
	// 翻訳済み文字列の参照は、次の言語切替が成功するまで有効.
	const std::string& GetText(const std::string& Key) const
	{
		const auto it{ m_Strings.find(Key) };
		if (it != m_Strings.end()) { return it->second; }

		// 未登録キーはキャッシュして同じ文字列への参照を返し続ける(ImGuiへ渡す際の寿命対策).
		return m_MissCache.try_emplace(Key, Key).first->second;
	}

private:
	/**********************************************************
	* @brief     : 言語ファイルを読み込む.
	* @param[in] : Language 言語名.
	* @param[out]: Out      読み込んだ文字列の格納先.
	* @return    : bool     読み込みに成功したらtrue.
	**********************************************************/
	bool ReadLanguageFile(const std::string& Language, std::unordered_map<std::string, std::string>& Out) const
	{
		const std::filesystem::path path =
			std::filesystem::path(LOCALIZATION_DIR) / (Language + ".json");

		std::ifstream file{ path };
		if (!file) { return false; }

		try {
			nlohmann::json root{};
			file >> root;
			if (!root.is_object()) { return false; }

			Out.clear();
			for (auto it{ root.begin() }; it != root.end(); ++it)
			{
				if (!it.value().is_string()) { continue; }
				Out[it.key()] = it.value().get<std::string>();
			}
			return true;
		}
		catch (const nlohmann::json::exception&) {
			return false;
		}
	}

private:
	std::string m_Language; // 現在の言語.

	std::unordered_map<std::string, std::string> m_Strings; // キー→現在言語の文字列.
	mutable std::unordered_map<std::string, std::string> m_MissCache; // 未登録キーの参照安定化用.
};
