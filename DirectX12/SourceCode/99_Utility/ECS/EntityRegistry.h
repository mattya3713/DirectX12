#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

#include "EntityTypes.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : Entityの生成・破棄・生存判定を管理するレジストリ.
*            : 通常の破棄時と再利用時にGenerationを進め、Indexをフリーリストで管理する.
*            : 世代が上限に達したIndexは再利用しない.
**********************************************************************************/

namespace ECS {

	class EntityRegistry final
	{
	public:
		EntityRegistry()
			: m_Generations{ }
			, m_FreeIndices{ }
			, m_RetiredCount{ }
		{
		}

		// Entityを生成する.
		Entity Create()
		{
			std::uint32_t index{ 0 };
			std::uint32_t generation{ FIRST_GENERATION };

			if (m_FreeIndices.empty())
			{
				// 無効なIndexに達したら生成を中断する.
				if (m_Generations.size() >= INVALID_INDEX) { throw std::length_error("Too many entities"); }

				index = static_cast<std::uint32_t>(m_Generations.size());
				m_Generations.push_back(generation);
			}
			else
			{
				index = m_FreeIndices.back();
				m_FreeIndices.pop_back();
				generation = ++m_Generations[index]; // 再利用時は世代を進める.
			}

			return { index, generation };
		}

		// 指定数のEntityを破棄するための空きを確保する.
		void ReserveDestroySlots(std::size_t Count)
		{
			if (Count > m_FreeIndices.max_size() - m_FreeIndices.size()) { throw std::length_error("Too many entities"); }
			m_FreeIndices.reserve(m_FreeIndices.size() + Count);
		}

		// Entityを破棄する(存在しない場合はfalse).
		bool Destroy(const Entity& Entity)
		{
			if (!IsAlive(Entity)) { return false; }

			// 世代の周回による古いEntityの復活を防ぐ.
			if (m_Generations[Entity.Index] == std::numeric_limits<std::uint32_t>::max())
			{
				m_Generations[Entity.Index] = 0;
				++m_RetiredCount;
				return true;
			}

			m_FreeIndices.push_back(Entity.Index);
			++m_Generations[Entity.Index];
			return true;
		}

		// Entityが生存しているか(破棄済みの偶数世代は無効).
		bool IsAlive(const Entity& Entity) const noexcept
		{
			return Entity.IsValid()
				&& Entity.Index < m_Generations.size()
				&& (Entity.Generation & 1u) != 0u
				&& m_Generations[Entity.Index] == Entity.Generation;
		}

		// 生存しているEntity数.
		std::size_t AliveCount() const noexcept
		{
			return m_Generations.size() - m_FreeIndices.size() - m_RetiredCount;
		}

	private:
		std::vector<std::uint32_t> m_Generations;  // Indexごとの現在世代(0は再利用終了).
		std::vector<std::uint32_t> m_FreeIndices;  // 破棄済みIndexの再利用待ち.
		std::size_t m_RetiredCount; // 再利用を終了したIndex数.
	};

} // namespace ECS
