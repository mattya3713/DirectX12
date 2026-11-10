#pragma once

#include <cstddef>
#include <unordered_set>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 登録済みインスタンスと二重返却を検出する. 所有権は持たない.
*            : スレッド非対応.
**********************************************************************************/

template<typename T>
class OwnershipTracker final
{
public:
	OwnershipTracker() = default;

	OwnershipTracker(const OwnershipTracker&)            = delete;
	OwnershipTracker& operator=(const OwnershipTracker&) = delete;

	// ポインタを登録する(nullptrまたは登録済みならfalse).
	bool Track(T* pInstance)
	{
		if (!pInstance) { return false; }
		return m_Active.insert(pInstance).second;
	}

	// 登録を解除する(未登録ならfalse).
	bool Untrack(T* pInstance)
	{
		return m_Active.erase(pInstance) > 0;
	}

	// 登録済みか確認する.
	bool IsTracked(const T* pInstance) const noexcept
	{
		return m_Active.contains(pInstance);
	}

	std::size_t ActiveCount() const noexcept { return m_Active.size(); }

private:
	std::unordered_set<const T*> m_Active; // 登録中のインスタンス(非所有).
};
