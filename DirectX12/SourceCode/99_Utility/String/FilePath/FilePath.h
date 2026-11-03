/****************************
*	ファイルパスのあれそれ.
*   担当:淵脇 未来
****/
#pragma once

#include <string>
#include <utility>

namespace MyFilePath {
	constexpr char DEFAULT_SPLITTER = '*'; // テクスチャパスの区切り文字.

	/**********************************************************
	* @brief     : パスを区切り文字の前後に分ける.
	* @param[in] : Path     対象のパス.
	* @param[in] : Splitter 区切り文字.
	* @return    : 分割した文字列のペア.
	**********************************************************/
	static inline std::pair<std::string, std::string> SplitFileName(const std::string& Path, const char Splitter = DEFAULT_SPLITTER);

	// 拡張子を取得する.
	static inline std::string GetExtension(const std::string& Path);
	static inline std::wstring GetExtension(const std::wstring& Path);

	/**********************************************************
	* @brief     : モデルからの相対テクスチャパスを変換する.
	* @param[in] : ModelPath モデルのパス.
	* @param[in] : TexPath   モデルから見たテクスチャのパス.
	* @return    : アプリから見たテクスチャのパス.
	**********************************************************/
	static inline std::string GetTexPath(const std::string& ModelPath, const char* TexPath);

	// スラッシュをバックスラッシュに置き換える.
	static inline void ReplaceSlashWithBackslash(std::string* Path);
}

#include "FilePath.inl"
