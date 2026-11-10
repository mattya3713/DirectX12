#pragma once

#include <cassert>
#include <cstddef>
#include <limits>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : シングルスレッド用の汎用オブジェクトプール.
* @pattern   : Object Pool.
**********************************************************************************/

template<typename T>
class ObjectPool final
{
public:
	ObjectPool()
		: m_Owned			{ }
		, m_Active			{ }
		, m_Free			{ }
		, m_OwnedIndices	{ }
		, m_ActivePositions	{ }
		, m_CreatedCount	{ 0 }
	{
	}
	~ObjectPool() = default;

	ObjectPool(const ObjectPool&)            = delete;
	ObjectPool& operator=(const ObjectPool&) = delete;
	ObjectPool(ObjectPool&&)                 = delete;
	ObjectPool& operator=(ObjectPool&&)      = delete;

	// Resetへ取得時の引数を渡し、以前の所有者参照を残さない.
	template<typename... Args>
	T* Acquire(Args&&... Args_)
	{
		T* p_object{ nullptr };
		const bool is_new{ m_Free.empty() };

		if (is_new)
		{
			// 生成後に返却先を確保し、返却時の確保を避ける.
			std::unique_ptr<T> p_created{ std::make_unique<T>(std::forward<Args>(Args_)...) };

			if (m_Owned.size() >= m_Free.max_size()) { throw std::length_error("ObjectPool: free capacity exceeded"); }
			ReserveFree(m_Owned.size() + 1);

			m_Owned.push_back(std::move(p_created));
			p_object = m_Owned.back().get();
			try
			{
				m_OwnedIndices.emplace(p_object, m_Owned.size() - 1);
				m_ActivePositions.push_back(INACTIVE_POSITION);
			}
			catch (...)
			{
				m_OwnedIndices.erase(p_object);
				m_Owned.pop_back();
				throw;
			}
		}
		else
		{
			p_object = m_Free.back();
			m_Free.pop_back();
		}

		try
		{
			if constexpr (requires { p_object->Reset(std::forward<Args>(Args_)...); })
			{
				p_object->Reset(std::forward<Args>(Args_)...);
			}
			m_Active.push_back(p_object);
		}
		catch (...)
		{
			// 取得に失敗した場合はプールの管理状態を戻す.
			if (is_new)
			{
				// 再入で末尾が変わっていても、失敗した要素だけを除く.
				const std::size_t owned_index{ m_OwnedIndices.at(p_object) };
				if (owned_index + 1 < m_Owned.size())
				{
					T* const p_moved{ m_Owned.back().get() };
					std::swap(m_Owned[owned_index], m_Owned.back());
					m_ActivePositions[owned_index] = m_ActivePositions.back();
					m_OwnedIndices.at(p_moved) = owned_index;
				}
				m_OwnedIndices.erase(p_object);
				m_Owned.pop_back();
				m_ActivePositions.pop_back();
			}
			else
			{
				m_Free.push_back(p_object);
			}
			throw;
		}

		const std::size_t owned_index = m_OwnedIndices.at(p_object);
		m_ActivePositions[owned_index] = m_Active.size() - 1;
		if (is_new) { ++m_CreatedCount; }
		return p_object;
	}

	// swap & popで返すため、使用中オブジェクトの順序は変わる.
	void Release(T* pObject)
	{
		if (!pObject) { return; }

		const auto owned_it = m_OwnedIndices.find(pObject);
		if (owned_it == m_OwnedIndices.end())
		{
			assert(false && "ObjectPool: 所有していないポインタがReleaseされました");
			return;
		}

		const std::size_t owned_index = owned_it->second;
		const std::size_t active_position = m_ActivePositions[owned_index];
		if (active_position == INACTIVE_POSITION)
		{
			assert(false && "ObjectPool: 同じポインタが二重にReleaseされました");
			return;
		}

		m_Free.push_back(pObject);
		T* p_moved = m_Active.back();
		m_Active[active_position] = p_moved;
		m_Active.pop_back();
		m_ActivePositions[m_OwnedIndices.at(p_moved)] = active_position;
		m_ActivePositions[owned_index] = INACTIVE_POSITION;
	}

	// プールは返却用デリータを持つshared_ptrより長生きさせる.
	template<typename... Args>
	std::shared_ptr<T> AcquireShared(Args&&... Args_)
	{
		return std::shared_ptr<T>(Acquire(std::forward<Args>(Args_)...), [this](T* pObject) { Release(pObject); });
	}

	// 走査中のAcquire/Releaseは禁止(イテレータが無効になる).
	template<typename Func>
	void ForEachActive(Func&& Func_)
	{
		for (T* p_object : m_Active)
		{
			Func_(*p_object);
		}
	}

	template<typename Func>
	void ForEachActive(Func&& Func_) const
	{
		for (const T* p_object : m_Active)
		{
			Func_(*p_object);
		}
	}

	std::size_t GetActiveCount() const noexcept { return m_Active.size(); }
	std::size_t GetFreeCount() const noexcept { return m_Free.size(); }
	std::size_t GetCreatedCount() const noexcept { return m_CreatedCount; } // 累積新規生成数(再利用では増えない).
	void ClearStats() noexcept { m_CreatedCount = 0; }

private:
	static constexpr std::size_t INACTIVE_POSITION = (std::numeric_limits<std::size_t>::max)();

	// 返却先の容量を必要数まで確保する.
	void ReserveFree(std::size_t Required)
	{
		if (m_Free.capacity() >= Required) { return; }

		const std::size_t max_size = m_Free.max_size();
		const std::size_t current   = m_Free.capacity();
		std::size_t new_capacity{ current > max_size - current ? max_size : current * 2 };
		if (new_capacity < Required) { new_capacity = Required; }
		m_Free.reserve(new_capacity);
	}

	std::vector<std::unique_ptr<T>> m_Owned;  // 全オブジェクトの所有(破棄はここで一括).
	std::vector<T*>                 m_Active; // 使用中.
	std::vector<T*>                 m_Free;   // 再利用待ち.
	std::unordered_map<T*, std::size_t> m_OwnedIndices; // ポインタから固定スロットを引く.
	std::vector<std::size_t> m_ActivePositions; // 固定スロットごとのActive内位置.
	std::size_t m_CreatedCount; // 累積新規生成数.
};
