#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "00_Game/50_Enemy/Definition/EnemyDefinition.h"
#include "99_Utility/Data/DataTable.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 敵種別定義を読み込み、IDから検索する.
**********************************************************************************/

class EnemyDefinitionCatalog final
{
public:
	EnemyDefinitionCatalog()
		: m_Table{ "Id" }
	{
	}

	EnemyDefinitionCatalog(const EnemyDefinitionCatalog&)            = delete;
	EnemyDefinitionCatalog& operator=(const EnemyDefinitionCatalog&) = delete;

	// 既定のフォールバック定義(未登録IDを問い合わせた際に返る無害な値).
	static const EnemyDefinition& Fallback()
	{
		static const EnemyDefinition fallback{
			std::string("fallback"), std::string("Unknown"),
			std::string(), 100.0f, 3.0f, std::string(), std::string() };
		return fallback;
	}

	// JSONから敵定義を読み込み、不正な定義を除く.
	bool Load(const std::filesystem::path& Path)
	{
		if (!m_Table.Load(Path)) { return false; }

		// 不正データを除去(from_json段階では欠損補完のみのため、ここで成立性を見る).
		std::vector<std::string> invalid_keys{};
		for (const auto& [key, definition] : m_Table)
		{
			if (!definition.IsValid()) { invalid_keys.push_back(key); }
		}
		for (const std::string& key : invalid_keys)
		{
			m_Table.Remove(key);
		}

		return true;
	}

	// ID検索(見つからなければnullptr).
	const EnemyDefinition* Find(const std::string& Id) const noexcept
	{
		return m_Table.Find(Id);
	}

	// ID検索(見つからなければFallback()を返す. 呼び出し側でnullチェックが不要).
	const EnemyDefinition& GetOrFallback(const std::string& Id) const
	{
		const EnemyDefinition* cp_definition{ Find(Id) };
		return cp_definition ? *cp_definition : Fallback();
	}

	// 存在確認.
	bool Contains(const std::string& Id) const noexcept { return m_Table.Contains(Id); }

	// 登録済みIDの一覧を取得する(エディタのコンボ候補等).
	std::vector<std::string> GetIds() const
	{
		std::vector<std::string> ids{};
		ids.reserve(m_Table.GetSize());
		for (const auto& [key, value] : m_Table) { ids.push_back(key); }
		return ids;
	}

	// 登録数の設定.
	size_t GetSize() const noexcept { return m_Table.GetSize(); }

private:
	DataTable<EnemyDefinition> m_Table; // キーフィールドはId.
};
