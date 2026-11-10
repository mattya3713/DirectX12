#include "String.h"

#include <Windows.h>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stdexcept>
namespace MyString 
{
	// 値,型; 形式から値を取り出す.
	std::string ExtractAmount(const std::string& Str)
	{
		std::istringstream input { Str };
		std::string value {};
		std::string type {};
		if (!std::getline(input, value, ',') || !std::getline(input, type, ';')) { return {}; }

		if (!type.empty() && type.back() == '\n') { type.pop_back(); }

		// 浮動小数点は小数第一位までに揃える.
		if (type == "float")
		{
			const float number { std::strtof(value.c_str(), nullptr) };
			std::ostringstream output {};
			output << std::fixed << std::setprecision(1) << number;
			return output.str();
		}

		if (type == "bool") { return (value == "true" || value == "1") ? "true" : "false"; }
		return value;
	}

	// 特定の行を取り出す.
	std::string ExtractLine(const std::string& Str, int Line)
	{
		if (Line < 0) { return {}; }

		std::istringstream input { Str };
		std::string line {};
		// 指定行まで読み進める.
		for (int i { 0 }; i < Line; ++i)
		{
			if (!std::getline(input, line)) { return {}; }
		}
		if (!std::getline(input, line)) { return {}; }
		return line;
	}

	// 文字列をfloatへ変換.
	float Stof(const std::string& Str)
	{
		try {
			return std::stof(Str);
		}
		catch (const std::invalid_argument& e) {
			std::cerr << "引数無効だぜ: " << e.what() << std::endl;
		}
		catch (const std::out_of_range& e) {
			std::cerr << "数値が範囲外だぜ: " << e.what() << std::endl;
		}
		return 0.0f;
	}

	// 文字列をboolへ変換.
	bool Stob(const std::string& Str)
	{
		return (Str == "true" || Str == "1");
	}

	// ワイド文字をマルチバイトに変換.
	std::string WStringToString(const std::wstring& WideStr)
	{
		const int size { WideCharToMultiByte(CP_THREAD_ACP, 0, WideStr.c_str(), -1, nullptr, 0, nullptr, nullptr) };
		if (size == 0) { return {}; }
		std::string result(static_cast<std::size_t>(size), '\0');
		if (WideCharToMultiByte(CP_THREAD_ACP, 0, WideStr.c_str(), -1, result.data(), size, nullptr, nullptr) == 0) { return {}; }
		result.pop_back();
		return result;
	}

	// マルチバイト文字列をワイド文字列に変換する.
	std::wstring StringToWString(const std::string& Str)
	{
		const int size { MultiByteToWideChar(CP_THREAD_ACP, 0, Str.c_str(), -1, nullptr, 0) };
		if (size == 0) { return {}; }
		std::wstring result(static_cast<std::size_t>(size), L'\0');
		if (MultiByteToWideChar(CP_THREAD_ACP, 0, Str.c_str(), -1, result.data(), size) == 0) { return {}; }
		result.pop_back();
		return result;
	}

	// UTF-16からスレッドのANSIコードページへ変換.
	std::string UTF16ToUTF8(const std::u16string& UTF16)
	{
		if (UTF16.empty()) { return {}; }
		const int size{ WideCharToMultiByte(CP_THREAD_ACP, 0, reinterpret_cast<const wchar_t*>(UTF16.data()),
			static_cast<int>(UTF16.size()), nullptr, 0, nullptr, nullptr) };

		// 変換失敗時は空文字列を返す.
		if (size == 0) {
			const DWORD error{ GetLastError() };
			std::cerr << "WideCharToMultiByte failed with error: " << error << std::endl;

			return {};
		}

		std::string encoded(static_cast<std::size_t>(size), '\0');

		if (WideCharToMultiByte(CP_THREAD_ACP, 0, reinterpret_cast<const wchar_t*>(UTF16.data()),
			static_cast<int>(UTF16.size()), encoded.data(), size, nullptr, nullptr) == 0) {

			const DWORD error{ GetLastError() };
			std::cerr << "WideCharToMultiByte failed with error: " << error << std::endl;

			return {};
		}

		return encoded;
	}

	// スレッドのANSIコードページからUTF-16へ変換.
	std::u16string UTF8ToUTF16(const std::string& Encoded)
	{
		if (Encoded.empty()) { return {}; }

		const int size{ MultiByteToWideChar(CP_THREAD_ACP, 0, Encoded.c_str(), static_cast<int>(Encoded.size()), nullptr, 0) };

		// 変換失敗時は空文字列を返す.
		if (size == 0) {
			const DWORD error{ GetLastError() };
			std::cerr << "MultiByteToWideChar failed with error: " << error << std::endl;

			return {};
		}

		std::u16string utf16_buf(static_cast<std::size_t>(size), u'\0');

		const int result{ MultiByteToWideChar(CP_THREAD_ACP, 0, Encoded.c_str(), static_cast<int>(Encoded.size()),
			reinterpret_cast<wchar_t*>(utf16_buf.data()), size) };

		if (result == 0) {
			const DWORD error{ GetLastError() };
			std::cerr << "MultiByteToWideChar failed with error: " << error << std::endl;

			return {};
		}

		return utf16_buf;
	}
}
