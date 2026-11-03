#include <cassert>

#include "99_Utility/String/String.h"

int main()
{
	assert(MyString::ExtractAmount("42,;") == "42");
	assert(MyString::ExtractAmount("42,int;") == "42");
	assert(MyString::ExtractAmount("1,bool;") == "true");
	assert(MyString::ExtractAmount("false,bool;") == "false");
	assert(MyString::ExtractAmount("text,custom;") == "text");
	assert(MyString::ExtractAmount("text,").empty());
	assert(MyString::ExtractAmount("3.14,float;") == "3.1");
	assert(MyString::ExtractAmount("invalid").empty());
	assert(MyString::ExtractLine("first\nsecond\nthird", 0) == "first");
	assert(MyString::ExtractLine("first\nsecond\nthird", 1) == "second");
	assert(MyString::ExtractLine("first\nsecond\nthird", 3).empty());
	assert(MyString::ExtractLine("first", -1).empty());
	assert(MyString::WStringToString(L"").empty());
	assert(MyString::StringToWString("").empty());
	assert(MyString::WStringToString(L"Senzan 123") == "Senzan 123");
	assert(MyString::StringToWString("Senzan 123") == L"Senzan 123");
}
