#pragma once
#include "FilePath.h"

namespace MyFilePath {

	// 区切り文字の前後に分ける.
	inline std::pair<std::string, std::string> SplitFileName(const std::string& Path, const char Splitter)
	{
		const std::string::size_type index{ Path.find(Splitter) };
		if (index == std::string::npos) { return { Path, {} }; }
		return { Path.substr(0, index), Path.substr(index + 1) };
	}

	// 拡張子を取得する.
	inline std::string GetExtension(const std::string& Path)
	{
		const std::string::size_type index{ Path.rfind('.') };
		if (index == std::string::npos) { return {}; }
		return Path.substr(index + 1);
	}

	// 拡張子を取得する.
	inline std::wstring GetExtension(const std::wstring& Path)
	{
		const std::wstring::size_type index{ Path.rfind(L'.') };
		if (index == std::wstring::npos) { return {}; }
		return Path.substr(index + 1);
	}

	// モデルから見たテクスチャパスを変換する.
	inline std::string GetTexPath(const std::string& ModelPath, const char* TexPath)
	{
		const std::string::size_type path_index{ ModelPath.find_last_of("/\\") };
		if (path_index == std::string::npos) { return ModelPath + TexPath; }
		return ModelPath.substr(0, path_index + 1) + TexPath;
	}

	// スラッシュをバックスラッシュに置き換える.
	inline void ReplaceSlashWithBackslash(std::string* Path)
	{
		if (Path == nullptr) { return; }
		for (char& character : *Path) {
			if (character == '/') { character = '\\'; }
		}
	}
}
