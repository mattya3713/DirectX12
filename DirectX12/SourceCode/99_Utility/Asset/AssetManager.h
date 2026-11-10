#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : アセットの弱参照キャッシュ.
**********************************************************************************/

template<typename T>
class AssetManager final
{
public:
	AssetManager()
		: m_Cache{ }
	{
	}
	~AssetManager() = default;

	AssetManager(const AssetManager&)            = delete;
	AssetManager& operator=(const AssetManager&) = delete;

	/**********************************************************
	* @brief     : 参照が残っていれば共有し、なければ読み込む.
	* @param[in] : Path   アセットのパス.
	* @param[in] : Loader 未登録・参照切れの場合に呼ぶ読み込み処理.
	* @return    : 取得した共有参照. 読み込めない場合はnullptr.
	**********************************************************/
	std::shared_ptr<T> Load(const std::filesystem::path& Path,
		std::function<std::shared_ptr<T>(const std::filesystem::path&)> Loader)
	{
		const std::string key{ MakeKey(Path) };

		if (std::shared_ptr<T> cached = FindCached(key)) { return cached; }

		std::shared_ptr<T> loaded{ Loader ? Loader(Path) : nullptr };
		if (loaded) { m_Cache[key] = loaded; }
		return loaded;
	}

	// パスから使用中のアセットを探す.
	std::shared_ptr<T> Find(const std::filesystem::path& Path) const
	{
		return FindCached(MakeKey(Path));
	}

	/**********************************************************
	* @brief     : アセットの弱参照を登録する.
	* @param[in] : Path     アセットのパス.
	* @param[in] : Instance 登録する共有参照(nullptrなら登録しない).
	**********************************************************/
	void Register(const std::filesystem::path& Path, std::shared_ptr<T> Instance)
	{
		if (Instance) { m_Cache[MakeKey(Path)] = std::move(Instance); }
	}

	// キャッシュから外しても、使用中の実体は解放しない.
	void Unload(const std::filesystem::path& Path)
	{
		m_Cache.erase(MakeKey(Path));
	}

	// 参照切れの登録を取り除く.
	void ClearExpired()
	{
		for (auto it{ m_Cache.begin() }; it != m_Cache.end();)
		{
			if (it->second.expired()) { it = m_Cache.erase(it); }
			else { ++it; }
		}
	}

	// 登録数の設定(参照切れを含む).
	size_t GetSize() const noexcept { return m_Cache.size(); }

private:
	// 大文字小文字やシンボリックリンクは同一視しない.
	static std::string MakeKey(const std::filesystem::path& Path)
	{
		return Path.lexically_normal().generic_string();
	}

	// 参照切れなら登録を取り除き、nullptrを返す.
	std::shared_ptr<T> FindCached(const std::string& Key) const
	{
		const auto it{ m_Cache.find(Key) };
		if (it == m_Cache.end()) { return nullptr; }

		if (std::shared_ptr<T> cached = it->second.lock()) { return cached; }
		m_Cache.erase(it);
		return nullptr;
	}

private:
	mutable std::unordered_map<std::string, std::weak_ptr<T>> m_Cache; // 弱参照キャッシュ。const検索でも参照切れを除く.
};
