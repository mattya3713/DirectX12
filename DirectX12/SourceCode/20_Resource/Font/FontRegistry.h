#pragma once

#include <filesystem>
#include <string>
#include <vector>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : IDからフォントを選ぶレジストリ.
**********************************************************************************/

class FontRegistry final
{
public:
	using LoaderFn = int (*)(const std::string& File, const std::wstring& Family, int PixelHeight);

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : 登録したフォントの情報.
	**********************************************************************************/
	struct Entry
	{
		std::string  Id;     // フォントID.
		std::string  File;   // フォントファイルのパス.
		std::wstring Family; // フォント名.
		int  PixelHeight  = 32;    // 文字の高さ(ピクセル).
		int  LoaderFontId = -1;    // FontLoaderが返したID(-1=未解決).
		bool Fallback     = false; // 解決時にファイルが無い、または読み込みに失敗.
	};

public:
	FontRegistry() = delete;

	// JSONのfonts配列(id/file/family/size)を登録する. 戻り値は重複を含む有効IDの件数.
	static int LoadRegistry(const std::filesystem::path& JsonPath);

	/**********************************************************
	* @brief     : フォントを登録する. 同じIDは既存を優先する.
	* @param[in] : Id          フォントのID.
	* @param[in] : File        フォントファイルのパス.
	* @param[in] : Family      フォント名.
	* @param[in] : PixelHeight 文字の高さ(ピクセル).
	* @return    : int         登録済みの読み込みID. 未解決なら-1.
	**********************************************************/
	static int Register(const std::string& Id, const std::string& File,
		const std::wstring& Family, int PixelHeight);

	// 成功した解決結果をキャッシュする. 未登録や読み込み失敗は-1.
	static int Resolve(const std::string& Id);

	// 登録一覧の参照. 登録・消去後は要素への参照を使わない.
	static const std::vector<Entry>& Entries();

	// 登録だけを消す. FontLoaderのキャッシュは残る.
	static void Clear();

	// フォント解放時に、解決済みIDを無効にする.
	static void ResetResolvedFonts() noexcept;

	// テスト時に読み込み処理を差し替える.
	static void SetLoaderForTest(LoaderFn Fn) noexcept { s_Loader = Fn; }

private:
	/**********************************************************
	* @brief     : フォントを読み込む.
	* @param[in] : File        フォントファイルのパス.
	* @param[in] : Family      フォント名.
	* @param[in] : PixelHeight 文字の高さ(ピクセル).
	* @return    : int         読み込み済みフォントのID.
	**********************************************************/
	static int DefaultLoader(const std::string& File, const std::wstring& Family, int PixelHeight);
	static LoaderFn s_Loader;
};
