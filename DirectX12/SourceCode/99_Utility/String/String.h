#pragma once
#include <string>
#include <typeinfo>
#include <sstream>

namespace MyString {
	// 値を文字列に変換する.
	template<typename T>
	std::string ToString(const T& Value)
	{
		std::stringstream ss {};
		ss << Value << "," << typeid(T).name() << ";";
		return ss.str();
	}
	// 文字列から値を戻す.
	template<typename T>
	T FromString(const std::string& Str)
	{
		std::stringstream ss { Str };
		T value {};
		ss >> value;
		return value;
	}

	// 値,型; 形式から値を取り出す.
	std::string ExtractAmount(const std::string& Str);

	/**********************************************************
	* @brief     : 指定した行を取り出す.
	* @param[in] : Str  対象の文字列.
	* @param[in] : Line 行番号(0から開始).
	* @return    : 指定行. 行が無い場合は空文字列.
	**********************************************************/
	std::string ExtractLine(const std::string& Str, int Line);

	// 文字列をfloatへ変換.
	float Stof(const std::string& Str);
	// 文字列をboolへ変換.
	bool Stob(const std::string& Str);

	// ワイド文字をマルチバイトに変換.
	std::string WStringToString(const std::wstring& WideStr);

	// マルチバイトをワイド文字に変換.
	std::wstring StringToWString(const std::string& Str);

	// UTF-16からスレッドのANSIコードページへ変換.
	std::string UTF16ToUTF8(const std::u16string& UTF16);

	// スレッドのANSIコードページからUTF-16へ変換.
	std::u16string UTF8ToUTF16(const std::string& Encoded);

}
