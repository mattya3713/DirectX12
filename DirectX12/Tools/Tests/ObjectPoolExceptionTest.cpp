#include "99_Utility/ObjectPool/ObjectPool.h"

#include <stdexcept>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/04.
* @brief     : 再利用時のReset失敗を検証する.
**********************************************************************************/
struct TestObject final
{
	bool Fail{ false };
	void Reset()
	{
		if (Fail) { throw std::runtime_error("reset"); }
	}
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/04.
* @brief     : 新規生成時のReset失敗を検証する.
**********************************************************************************/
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
	TestObject* p_first{ pool.Acquire() };
	TestObject* p_second{ pool.Acquire() };
	pool.Release(p_first);
	p_first->Fail = true;
	try { pool.Acquire(); return 1; }
	catch (const std::runtime_error&) {}
	if (pool.GetActiveCount() != 1 || pool.GetFreeCount() != 1) { return 2; }
	p_first->Fail = false;
	if (pool.Acquire() != p_first || pool.GetCreatedCount() != 2) { return 3; }
	pool.Release(p_second);
	pool.Release(p_first);
	if (pool.GetActiveCount() != 0 || pool.GetFreeCount() != 2) { return 4; }

	ObjectPool<FailingObject> new_pool{};
	FailingObject::Fail = true;
	try { new_pool.Acquire(); return 5; }
	catch (const std::runtime_error&) {}
	if (new_pool.GetActiveCount() != 0 || new_pool.GetFreeCount() != 0 || new_pool.GetCreatedCount() != 0) { return 6; }
	FailingObject::Fail = false;
	FailingObject* p_recovered{ new_pool.Acquire() };
	new_pool.Release(p_recovered);
	if (new_pool.GetActiveCount() != 0 || new_pool.GetFreeCount() != 1) { return 7; }
	return 0;
}
