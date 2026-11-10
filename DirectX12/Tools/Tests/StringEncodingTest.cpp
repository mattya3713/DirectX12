#include <Windows.h>

#include <cassert>
#include <iostream>
#include <sstream>
#include <string>

#include "99_Utility/String/String.h"

int main()
{
	std::ostringstream errors{};
	std::streambuf* previous{ std::cerr.rdbuf(errors.rdbuf()) };
	const auto empty_narrow{ MyString::UTF16ToUTF8(u"") };
	const auto empty_wide{ MyString::UTF8ToUTF16("") };
	std::cerr.rdbuf(previous);
	if (!empty_narrow.empty() || !empty_wide.empty() || !errors.str().empty()) { return 1; }
	const std::u16string embedded{ u'A', u'\0', u'B' };
	if (MyString::UTF8ToUTF16(MyString::UTF16ToUTF8(embedded)) != embedded) { return 2; }
	const std::wstring wide { L"\u65e5\u672c" };
	BOOL used_default {};
	CPINFOEXW info {};
	assert(GetCPInfoExW(CP_THREAD_ACP, 0, &info));
	const UINT code_page { info.CodePage };
	const int size { WideCharToMultiByte(code_page, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr,
		code_page == CP_UTF8 ? nullptr : &used_default) };
	assert(size > 0);
	std::string encoded(static_cast<std::size_t>(size), '\0');
	assert(WideCharToMultiByte(code_page, 0, wide.data(), static_cast<int>(wide.size()), encoded.data(), size, nullptr,
		code_page == CP_UTF8 ? nullptr : &used_default) == size);
	if (!used_default)
	{
		assert(MyString::WStringToString(wide) == encoded);
		assert(MyString::StringToWString(encoded) == wide);
	}
}
