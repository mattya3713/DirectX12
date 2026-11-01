#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

/**********************************************************************************
* @author    : Coder(青龍/せいりゅう).
* @date      : 2026/08/23.
* @brief     : アセットの弱参照キャッシュ.
**********************************************************************************/

template<typename T>
class AssetManager final
{
public:
	AssetManager() = default;
	~AssetManager() = default;

	AssetManager(const AssetManager&)            = delete;
	AssetManager& operator=(const AssetManager&) = delete;

	// 参照が残っている間だけ、同じパスの実体を共有する.
	std::shared_ptr<T> Load(const std::filesystem::path& Path,
		std::function<std::shared_ptr<T>(const std::filesystem::path&)> Loader)
	{
		const std::string key = MakeKey(Path);

		if (std::shared_ptr<T> cached = FindLocked(key)) { return cached; }

		std::shared_ptr<T> loaded = Loader ? Loader(Path) : nullptr;
		if (loaded) { m_Cache[key] = loaded; }
		return loaded;
	}

	std::shared_ptr<T> Find(const std::filesystem::path& Path) const
	{
		return FindLocked(MakeKey(Path));
	}

	void Register(const std::filesystem::path& Path, std::shared_ptr<T> Instance)
	{
		if (Instance) { m_Cache[MakeKey(Path)] = std::move(Instance); }
	}

	// キャッシュから外しても、使用中の実体は解放しない.
	void Unload(const std::filesystem::path& Path)
	{
		m_Cache.erase(MakeKey(Path));
	}

	void ClearExpired()
	{
		for (auto it = m_Cache.begin(); it != m_Cache.end();)
		{
			if (it->second.expired()) { it = m_Cache.erase(it); }
			else { ++it; }
		}
	}

	// 期限切れのエントリも含む.
	size_t Size() const noexcept { return m_Cache.size(); }

private:
	// 大文字小文字やシンボリックリンクは同一視しない.
	static std::string MakeKey(const std::filesystem::path& Path)
	{
		return Path.lexically_normal().generic_string();
	}

	std::shared_ptr<T> FindLocked(const std::string& Key) const
	{
		const auto it = m_Cache.find(Key);
		if (it == m_Cache.end()) { return nullptr; }

		if (std::shared_ptr<T> cached = it->second.lock()) { return cached; }
		m_Cache.erase(it);
		return nullptr;
	}

	mutable std::unordered_map<std::string, std::weak_ptr<T>> m_Cache; // const検索でも期限切れのキーを掃除する.
};
