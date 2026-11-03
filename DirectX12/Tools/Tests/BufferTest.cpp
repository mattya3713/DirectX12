#include <cassert>
#include <stdexcept>

#include "99_Utility/Buffer/Buffer.h"

int main()
{
	Buffer buffer {};
	buffer.AddBuffer(42);
	assert(buffer.GetBuffer(0).Get<int>() == 42);
	Buffer copy { buffer };
	assert(copy.GetBuffer(0).Get<int>() == 42);
	buffer.ClearBuffer();
	bool threw {};
	try { (void)buffer.GetBuffer(0); }
	catch (const std::out_of_range&) { threw = true; }
	assert(threw && copy.GetBuffer(0).Get<int>() == 42);
}
