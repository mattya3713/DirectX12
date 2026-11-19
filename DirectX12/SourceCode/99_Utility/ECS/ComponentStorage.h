#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include "EntityTypes.h"

namespace ECS {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : コンポーネントを型に関係なく削除するインターフェース.
	**********************************************************************************/
	class IComponentStorage
	{
	public:
		virtual ~IComponentStorage() = default;
		// 対象のコンポーネントがあれば削除する.
		virtual bool RemoveIfPresent(const Entity& Entity) = 0;
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : 同じ型のコンポーネントをSparseSetで保持する.
	**********************************************************************************/
	template<typename T>
	class ComponentStorage final : public IComponentStorage
	{
	public:
		using iterator = typename std::vector<T>::iterator;
		using const_iterator = typename std::vector<T>::const_iterator;

	public:
		ComponentStorage()
			: m_DenseComponents{ }
			, m_DenseEntities  { }
			, m_SparseToDense  { }
		{
		}

		/**********************************************************
		* @brief     : 追加・上書きする. 無効IDや別世代の競合時は例外を送出する.
		* @param[in] : Entity 追加先のEntity.
		* @param[in] : Value  追加する値.
		* @return    : T&     追加または更新した値への参照.
		**********************************************************/
		T& Add(const Entity& Entity, const T& Value)
		{
			if (!Entity.IsValid()) { throw std::invalid_argument("Invalid entity"); }
			if (T* existing{ TryGet(Entity) })
			{
				*existing = Value;
				return *existing;
			}

			if (Entity.Index < m_SparseToDense.size() && m_SparseToDense[Entity.Index] != INVALID_DENSE)
			{
				throw std::logic_error("Entity index belongs to another generation");
			}

			GrowFor(Entity.Index);

			m_DenseComponents.push_back(Value);
			try
			{
				m_DenseEntities.push_back(Entity);
			}
			catch (...)
			{
				m_DenseComponents.pop_back();
				throw;
			}
			m_SparseToDense[Entity.Index] = static_cast<std::uint32_t>(m_DenseEntities.size() - 1);

			return m_DenseComponents.back();
		}

		// Componentを取得する(無ければnullptr).
		T* TryGet(const Entity& Entity) noexcept
		{
			const std::uint32_t dense_index{ DenseIndexOf(Entity) };
			return (dense_index != INVALID_DENSE) ? &m_DenseComponents[static_cast<std::size_t>(dense_index)] : nullptr;
		}

		const T* TryGet(const Entity& Entity) const noexcept
		{
			const std::uint32_t dense_index{ DenseIndexOf(Entity) };
			return (dense_index != INVALID_DENSE) ? &m_DenseComponents[static_cast<std::size_t>(dense_index)] : nullptr;
		}

		// Componentを削除する(存在しなければfalse). 削除はswap-and-pop(O(1)).
		// 例外を出さないコピーが使える場合は、生存中の末尾要素を保護する.
		// どちらの代入も例外を出す型では、失敗時に要素が変化し得る.
		bool Remove(const Entity& Entity)
		{
			const std::uint32_t dense_index{ DenseIndexOf(Entity) };
			if (dense_index == INVALID_DENSE) { return false; }

			const std::size_t index{ static_cast<std::size_t>(dense_index) };
			const std::size_t last{ m_DenseComponents.size() - 1 };

			if (index != last)
			{
				// 末尾要素を詰め替えて、そのEntityの逆引きも更新する.
				if constexpr (std::is_nothrow_copy_assignable_v<T> && !std::is_nothrow_move_assignable_v<T>)
				{
					m_DenseComponents[index] = m_DenseComponents[last];
				}
				else
				{
					m_DenseComponents[index] = std::move(m_DenseComponents[last]);
				}
				m_DenseEntities[index]   = m_DenseEntities[last];
				m_SparseToDense[m_DenseEntities[index].Index] = static_cast<std::uint32_t>(index);
			}

			m_DenseComponents.pop_back();
			m_DenseEntities.pop_back();
			m_SparseToDense[Entity.Index] = INVALID_DENSE;

			return true;
		}

		// Entityの全Component削除時に呼ぶ(Entity破棄時).
		bool RemoveIfPresent(const Entity& Entity) override { return Remove(Entity); }

		bool Has(const Entity& Entity) const noexcept { return DenseIndexOf(Entity) != INVALID_DENSE; }

		std::size_t Size() const noexcept { return m_DenseComponents.size(); }

		iterator begin() noexcept { return m_DenseComponents.begin(); }
		iterator end() noexcept   { return m_DenseComponents.end(); }
		const_iterator begin() const noexcept { return m_DenseComponents.begin(); }
		const_iterator end() const noexcept   { return m_DenseComponents.end(); }

		// 密配列に紐づくEntity(反復中の対応付け用).
		const Entity& EntityAt(std::size_t Index) const noexcept { return m_DenseEntities[Index]; }

	private:
		static constexpr std::uint32_t INVALID_DENSE = 0xFFFFFFFF;

		// Entity.Index → 密配列位置(存在しなければkInvalidDense).
		std::uint32_t DenseIndexOf(const Entity& Entity) const noexcept
		{
			if (!Entity.IsValid() || Entity.Index >= m_SparseToDense.size()) { return INVALID_DENSE; }
			const std::uint32_t dense{ m_SparseToDense[Entity.Index] };
			// 再利用されたIndexでも、古い世代からは参照させない.
			if (dense == INVALID_DENSE || m_DenseEntities[dense] != Entity) { return INVALID_DENSE; }
			return dense;
		}

		// Entity.Indexに対応する領域を確保する.
		void GrowFor(std::uint32_t Index)
		{
			if (Index >= m_SparseToDense.size()) { m_SparseToDense.resize(static_cast<std::size_t>(Index) + 1, INVALID_DENSE); }
		}

		std::vector<T> m_DenseComponents;             // 密な実体配列.
		std::vector<Entity> m_DenseEntities;          // 密配列各要素の所有Entity.
		std::vector<std::uint32_t> m_SparseToDense;   // Entity.Index → 密配列位置.
	};

} // namespace ECS
