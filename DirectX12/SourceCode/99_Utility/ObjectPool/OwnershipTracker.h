#pragma once

#include <cstddef>
#include <unordered_set>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : インスタンスの所有と二重返却を検出する. スレッド非対応.
**********************************************************************************/

template<typename T>
class OwnershipTracker final
{
public:
	OwnershipTracker() = default;

	OwnershipTracker(const OwnershipTracker&)            = delete;
	OwnershipTracker& operator=(const OwnershipTracker&) = delete;

	// 所有を登録する(false=既に登録済み=二重登録).
	bool Track(T* pInstance)
	{
		if (!pInstance) { return false; }
		return m_Active.insert(pInstance).second;
	}

	// 所有を解除する(false=所有していない=他プール由来または二重解除).
	bool Untrack(T* pInstance)
	{
		return m_Active.erase(pInstance) > 0;
	}

	// 所有しているか(所有権外ポインタの検出用).
	bool IsTracked(const T* pInstance) const noexcept
	{
		return m_Active.contains(pInstance);
	}

	std::size_t ActiveCount() const noexcept { return m_Active.size(); }

private:
	std::unordered_set<const T*> m_Active; // 所有中のインスタンス.
};
