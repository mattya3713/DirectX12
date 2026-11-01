#pragma once

#include <filesystem>
#include <string>
#include <vector>

/**********************************************************************************
* @date      : 2026-08-23.
* @brief     : IDからフォントを選ぶレジストリ.
**********************************************************************************/

class FontRegistry final
{
public:
	struct Entry
	{
		std::string Id;
		std::string File;
		std::wstring Family;
		int         PixelHeight = 32;
		int         LoaderFontId = -1; // FontLoaderが返したID(-1=未解決).
		bool        Fallback     = false; // 解決時にファイルが無い、または読み込みに失敗.
	};

	// JSONのfonts配列(id/file/family/size)を登録する. 戻り値は重複を含む有効IDの件数.
	static int LoadRegistry(const std::filesystem::path& JsonPath);

	// 同じIDは既存優先. 新規登録は未解決(-1)のままにする.
	static int Register(const std::string& Id, const std::string& File,
		const std::wstring& Family, int PixelHeight);

	// 成功した解決結果をキャッシュする. 未登録や読み込み失敗は-1.
	static int Resolve(const std::string& Id);

	static const std::vector<Entry>& Entries();

	// 登録だけを消す. FontLoaderのキャッシュは残る.
	static void Clear();

	// テスト時に読み込み処理を差し替える.
	typedef int (*LoaderFn)(const std::string& File, const std::wstring& Family, int PixelHeight);
	static void SetLoaderForTest(LoaderFn Fn) noexcept { s_Loader = Fn; }

private:
	static int DefaultLoader(const std::string& File, const std::wstring& Family, int PixelHeight);
	static LoaderFn s_Loader;
};
