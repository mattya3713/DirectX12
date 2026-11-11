#include "99_Utility/ObjectPool/ObjectPool.h"

#include <cstdlib>
#include <memory>
#include <new>
#include <vector>

namespace {
	bool g_FailAllocation{ false };

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : 生成後の返却先確保を失敗させるテスト用要素.
	**********************************************************************************/
	struct FailOnReservation final
	{
		FailOnReservation() noexcept { g_FailAllocation = true; }
		~FailOnReservation() noexcept { ++s_Destroyed; }

		static inline int s_Destroyed{}; // 取得に失敗して破棄された数.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : 生成中に同じプールから別の要素を取得する.
	**********************************************************************************/
	struct NestedObject final
	{
		/**********************************************************
		* @brief         : 外側の要素だけが入れ子の取得を行う.
		* @param[in,out] : Pool    取得元のプール.
		* @param[in]     : IsInner 内側の要素ならtrue.
		**********************************************************/
		NestedObject(ObjectPool<NestedObject>& Pool, bool IsInner)
		{
			if (!IsInner) { s_pInner = Pool.Acquire(Pool, true); }
		}

		static inline NestedObject* s_pInner{}; // 内側で取得した要素(非所有).
	};
}

// テスト中に確保を失敗させる.
void* operator new(std::size_t Size)
{
	if (g_FailAllocation) { throw std::bad_alloc{}; }
	if (void* p_memory{ std::malloc(Size == 0 ? 1 : Size) }) { return p_memory; }
	throw std::bad_alloc{};
}

void operator delete(void* pMemory) noexcept { std::free(pMemory); }
void operator delete(void* pMemory, std::size_t) noexcept { std::free(pMemory); }

int main()
{
	// 直接返却しても追加の確保が発生しない.
	ObjectPool<int> pool{};
	int* p_first{ pool.Acquire(1) };
	g_FailAllocation = true;
	try { pool.Release(p_first); }
	catch (const std::bad_alloc&) { g_FailAllocation = false; return 1; }
	g_FailAllocation = false;
	if (pool.GetActiveCount() != 0 || pool.GetFreeCount() != 1) { return 2; }

	// 共有ポインタからまとめて返却した要素を再利用できる.
	constexpr int SHARED_COUNT = 8;
	std::vector<std::shared_ptr<int>> held{};
	for (int i{}; i != SHARED_COUNT; ++i) { held.push_back(pool.AcquireShared(i)); }
	g_FailAllocation = true;
	held.clear();
	g_FailAllocation = false;
	if (pool.GetActiveCount() != 0 || pool.GetFreeCount() != SHARED_COUNT) { return 3; }
	for (int i{}; i != SHARED_COUNT; ++i) { held.push_back(pool.AcquireShared(i)); }
	if (pool.GetActiveCount() != SHARED_COUNT || pool.GetCreatedCount() != SHARED_COUNT) { return 4; }

	// 返却先を確保できなかった要素は破棄し、プールの件数を戻す.
	ObjectPool<FailOnReservation> failing{};
	try { failing.Acquire(); g_FailAllocation = false; return 5; }
	catch (const std::bad_alloc&) { g_FailAllocation = false; }
	if (failing.GetActiveCount() != 0 || failing.GetFreeCount() != 0 ||
		failing.GetCreatedCount() != 0 || FailOnReservation::s_Destroyed != 1) { return 6; }

	// 入れ子で生成した2要素も追加確保なしで返却できる.
	ObjectPool<NestedObject> nested_pool{};
	NestedObject* p_outer{ nested_pool.Acquire(nested_pool, false) };
	if (!p_outer || !NestedObject::s_pInner || nested_pool.GetActiveCount() != 2) { return 7; }
	g_FailAllocation = true;
	nested_pool.Release(p_outer);
	nested_pool.Release(NestedObject::s_pInner);
	g_FailAllocation = false;
	if (nested_pool.GetActiveCount() != 0 || nested_pool.GetFreeCount() != 2) { return 8; }
	return 0;
}
