#include "99_Utility/ObjectPool/ObjectPool.h"

#include <stdexcept>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/10.
* @brief     : Reset中の入れ子取得と例外を検証する.
**********************************************************************************/
struct Item final
{
	Item(ObjectPool<Item>*, bool Inner) : m_IsInner{ Inner } {}
	~Item() { if (m_IsInner) { ++s_DestroyedInner; } }

	void Reset(ObjectPool<Item>* pPool, bool Inner)
	{
		if (!Inner) {
			// 外側のReset中に別の要素を取得してから失敗させる.
			s_pNested = pPool->Acquire(pPool, true);
			if (s_IsReleaseInner) { pPool->Release(s_pNested); }
			throw std::runtime_error("outer reset");
		}
	}

	static inline Item* s_pNested{};
	static inline int s_DestroyedInner{};
	static inline bool s_IsReleaseInner{};
	bool m_IsInner;
};

int main()
{
	ObjectPool<Item> pool{};
	try { pool.Acquire(&pool, false); return 1; }
	catch (const std::runtime_error&) {}
	if (!Item::s_pNested || Item::s_DestroyedInner != 0 || pool.GetActiveCount() != 1 || pool.GetCreatedCount() != 1) { return 2; }
	pool.Release(Item::s_pNested);
	if (pool.GetActiveCount() != 0 || pool.GetFreeCount() != 1) { return 3; }
	if (pool.Acquire(&pool, true) != Item::s_pNested || pool.GetCreatedCount() != 1) { return 4; }

	ObjectPool<Item> second{};
	Item::s_pNested = nullptr;
	Item::s_IsReleaseInner = true;
	try { second.Acquire(&second, false); return 5; }
	catch (const std::runtime_error&) {}
	if (!Item::s_pNested || Item::s_DestroyedInner != 0 || second.GetActiveCount() != 0 || second.GetFreeCount() != 1) { return 6; }
	if (second.Acquire(&second, true) != Item::s_pNested || second.GetCreatedCount() != 1) { return 7; }
	return 0;
}
