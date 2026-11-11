#include "AnimationClipTable.h"

#include <filesystem>
#include <fstream>

// クリップの登録.
void AnimationClipTable::Set(const std::string& ClipName, const AnimationClipData& Data)
{
	m_Clips[ClipName] = Data;
}

// クリップの取得.
const AnimationClipData* AnimationClipTable::Find(const std::string& ClipName) const
{
	const auto it = m_Clips.find(ClipName);
	return (it != m_Clips.end()) ? &it->second : nullptr;
}

// クリップの読込.
bool AnimationClipTable::Load(const std::string& FilePath)
{
	std::ifstream file(FilePath);
	if (!file.is_open()) { return false; }

	// 全クリップを読み込めた場合だけ一覧を更新する.
	decltype(m_Clips) clips{};
	std::string clip_name{};
	AnimationClipData data{};
	while (file >> std::ws && !file.eof())
	{
		if (!(file >> clip_name >> data.StartFrame >> data.EndFrame >> data.Speed)) { return false; }
		clips[clip_name] = data;
	}
	if (file.bad() || !file.eof()) { return false; }

	m_Clips.swap(clips);
	return true;
}

// クリップの保存.
bool AnimationClipTable::Save(const std::string& FilePath) const
{
	const std::filesystem::path path(FilePath);
	if (path.has_parent_path()) {
		std::error_code error{};
		std::filesystem::create_directories(path.parent_path(), error);
		if (error) { return false; }
	}

	std::ofstream file(FilePath);
	if (!file.is_open()) { return false; }
	for (const auto& [clip_name, data] : m_Clips) {
		file << clip_name << ' ' << data.StartFrame << ' ' << data.EndFrame << ' ' << data.Speed << '\n';
	}
	file.close();
	return !file.fail();
}