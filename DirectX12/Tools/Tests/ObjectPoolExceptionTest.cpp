#include "99_Utility/ObjectPool/ObjectPool.h"

#include <stdexcept>

struct TestObject final
{
	bool Fail{ false };
	void Reset()
	{
		if (Fail) { throw std::runtime_error("reset"); }
	}
};

struct FailingObject final
{
	static bool Fail;
	void Reset()
	{
		if (Fail) { throw std::runtime_error("reset"); }
	}
};

bool FailingObject::Fail{ false };

int main()
{
	ObjectPool<TestObject> pool{};
	TestObject* first{ pool.Acquire() };
	TestObject* second{ pool.Acquire() };
	pool.Release(first);
	first->Fail = true;
	try { pool.Acquire(); return 1; }
	catch (const std::runtime_error&) {}
	if (pool.GetActiveCount() != 1 || pool.GetFreeCount() != 1) { return 2; }
	first->Fail = false;
	if (pool.Acquire() != first || pool.GetCreatedCount() != 2) { return 3; }
	pool.Release(second);
	pool.Release(first);
	if (pool.GetActiveCount() != 0 || pool.GetFreeCount() != 2) { return 4; }

	ObjectPool<FailingObject> new_pool{};
	FailingObject::Fail = true;
	try { new_pool.Acquire(); return 5; }
	catch (const std::runtime_error&) {}
	if (new_pool.GetActiveCount() != 0 || new_pool.GetFreeCount() != 0 || new_pool.GetCreatedCount() != 0) { return 6; }
	FailingObject::Fail = false;
	FailingObject* recovered{ new_pool.Acquire() };
	new_pool.Release(recovered);
	if (new_pool.GetActiveCount() != 0 || new_pool.GetFreeCount() != 1) { return 7; }
	return 0;
}
