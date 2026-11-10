#pragma once

#include <cstddef>
#include <memory>
#include <stdexcept>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ComponentStorage.h"
#include "EntityRegistry.h"
#include "SystemScheduler.h"

namespace ECS {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : Entity、コンポーネント、Systemを管理する.
	**********************************************************************************/
	class World final
	{
	public:
		World()
			: m_Registry    { }
			, m_Storages    { }
			, m_Scheduler   { }
			, m_DestroyQueue{ }
		{
		}
		~World() { Shutdown(); }

		World(const World&)            = delete;
		World& operator=(const World&) = delete;

		Entity CreateEntity() { return m_Registry.Create(); }

		// Entityを遅延破棄する. 登録後はIsAliveがfalseを返す.
		bool DestroyEntity(const Entity& Entity)
		{
			if (!m_Registry.IsAlive(Entity) || IsMarkedForDestruction(Entity)) { return false; }
			m_DestroyQueue.push_back(Entity);
			return true;
		}

		bool IsAlive(const Entity& Entity) const noexcept
		{
			return m_Registry.IsAlive(Entity) && !IsMarkedForDestruction(Entity);
		}

		// 遅延破棄を適用する(各Systemの終了後・フレーム末に呼ぶ).
		void FlushDestroyed()
		{
			// コンポーネントの削除前に破棄済みIndexの空きを確保する.
			m_Registry.ReserveDestroySlots(m_DestroyQueue.size());
			for (const Entity& entity : m_DestroyQueue)
			{
				if (!m_Registry.IsAlive(entity)) { continue; }
				for (auto& pair : m_Storages) { pair.second->RemoveIfPresent(entity); }
				m_Registry.Destroy(entity);
			}
			m_DestroyQueue.clear();
		}

		template<typename T>
		ComponentStorage<T>& GetOrCreateStorage()
		{
			const std::type_index key{ typeid(T) };
			const auto it{ m_Storages.find(key) };
			if (it != m_Storages.end()) { return *static_cast<ComponentStorage<T>*>(it->second.get()); }

			auto storage{ std::make_unique<ComponentStorage<T>>() };
			ComponentStorage<T>* raw{ storage.get() };
			m_Storages[key] = std::move(storage);
			return *raw;
		}
		/**********************************************************
		* @brief     : コンポーネントを追加する. 破棄済みなら例外を送出する.
		*            : 破棄予約中は実際の破棄まで追加できる.
		* @param[in] : Entity 追加先のEntity.
		* @param[in] : Args_  コンポーネントの初期化引数.
		* @return    : 追加したコンポーネントへの参照.
		**********************************************************/
		template<typename T, typename... Args>
		T& AddComponent(const Entity& Entity, Args&&... Args_)
		{
			if (!m_Registry.IsAlive(Entity)) { throw std::invalid_argument("Entity is not alive"); }
			return GetOrCreateStorage<T>().Add(Entity, T{ std::forward<Args>(Args_)... });
		}

		template<typename T>
		T* GetComponent(const Entity& Entity)
		{
			return GetOrCreateStorage<T>().TryGet(Entity);
		}

		template<typename T>
		bool HasComponent(const Entity& Entity) { return GetOrCreateStorage<T>().Has(Entity); }

		template<typename T>
		bool RemoveComponent(const Entity& Entity) { return GetOrCreateStorage<T>().Remove(Entity); }

		// 1種のComponentを持つ全Entityへ処理する.
		// 処理中に同じ型を追加・削除すると参照が無効になり、反復結果も変わり得る.
		template<typename T, typename Func>
		void ForEach(Func&& Func_)
		{
			auto& storage = GetOrCreateStorage<T>();
			for (size_t i{ 0 }; i < storage.Size(); ++i)
			{
				const Entity entity{ storage.EntityAt(i) };
				if (!IsAlive(entity)) { continue; }
				if (T* component = storage.TryGet(entity)) { Func_(entity, *component); }
			}
		}

		// 2種のComponentを持つ全Entityへ処理する(片方を基準にもう片方を検索).
		// 処理中に対象型を追加・削除すると参照が無効になり、反復結果も変わり得る.
		template<typename TFirst, typename TSecond, typename Func>
		void ForEach(Func&& Func_)
		{
			auto& first = GetOrCreateStorage<TFirst>();
			auto& second = GetOrCreateStorage<TSecond>();

			for (size_t i{ 0 }; i < first.Size(); ++i)
			{
				const Entity entity{ first.EntityAt(i) };
				if (!IsAlive(entity)) { continue; }

				TSecond* p_second{ second.TryGet(entity) };
				if (!p_second) { continue; }

				Func_(entity, *first.TryGet(entity), *p_second);
			}
		}

		/**********************************************************
		* @brief     : Systemを登録する.
		* @param[in] : Name   System名.
		* @param[in] : System 実行する処理.
		* @return    : std::size_t 登録順のインデックス.
		**********************************************************/
		std::size_t AddSystem(const std::string& Name, SystemScheduler::SystemFn System)
		{
			return m_Scheduler.Add(Name, std::move(System));
		}

		void RunSystems(float DeltaTime) { m_Scheduler.Run(*this, DeltaTime); }

		// WorldのShutdown: 全SystemとComponentを安全に解放する.
		void Shutdown()
		{
			m_Scheduler.Shutdown();
			m_Storages.clear();
			m_DestroyQueue.clear();
		}

		// デバッグ用統計.
		size_t GetAliveEntityCount() const noexcept { return m_Registry.AliveCount(); }
		size_t GetComponentTypeCount() const noexcept { return m_Storages.size(); }
		size_t GetSystemCount() const noexcept { return m_Scheduler.Count(); }
		float GetSystemExecutionSeconds(size_t Index) const noexcept { return m_Scheduler.GetLastExecutionSeconds(Index); }
		const std::string& GetSystemName(size_t Index) const noexcept { return m_Scheduler.GetSystemName(Index); }

	private:
		bool IsMarkedForDestruction(const Entity& TargetEntity) const noexcept
		{
			using QueuedEntity = ECS::Entity;
			for (const QueuedEntity& queued : m_DestroyQueue)
			{
				if (queued == TargetEntity) { return true; }
			}
			return false;
		}

		EntityRegistry m_Registry; // Entityの生存状態.
		std::unordered_map<std::type_index, std::unique_ptr<IComponentStorage>> m_Storages; // 型消去されたComponentStorage群.
		SystemScheduler m_Scheduler; // Systemの実行順.
		std::vector<Entity> m_DestroyQueue; // 破棄待ちのEntity.
	};

} // namespace ECS
