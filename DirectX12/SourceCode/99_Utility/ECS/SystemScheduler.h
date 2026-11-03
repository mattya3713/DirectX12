#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace ECS {

	class World;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : Systemを登録順に実行し、実行時間を記録する.
	**********************************************************************************/
	class SystemScheduler final
	{
	public:
		using SystemFn = std::function<void(World&, float)>;

	public:
		SystemScheduler() : m_Systems{ } {}

		/**********************************************************
		* @brief     : Systemを登録する.
		* @param[in] : Name   System名.
		* @param[in] : System 実行する処理.
		* @return    : 登録順のインデックス.
		**********************************************************/
		std::size_t Add(const std::string& Name, SystemFn System)
		{
			m_Systems.push_back({ Name, std::move(System), std::chrono::duration<float>::zero() });
			return m_Systems.size() - 1;
		}

		/**********************************************************
		* @brief        : 登録順にSystemを実行し、実行時間を記録する.
		* @param[in,out]: World 更新するWorld.
		* @param[in]    : DeltaTime 経過時間(秒).
		**********************************************************/
		void Run(World& World, float DeltaTime)
		{
			for (Entry& entry : m_Systems)
			{
				if (!entry.System) { continue; }

				const auto start = std::chrono::steady_clock::now();
				entry.System(World, DeltaTime);
				const auto end = std::chrono::steady_clock::now();

				entry.LastExecutionSeconds = std::chrono::duration<float>(end - start);
			}
		}

		// 全Systemを解放する(WorldのShutdown時に呼ぶ).
		void Shutdown() { m_Systems.clear(); }

		std::size_t Count() const noexcept { return m_Systems.size(); }

		// デバッグ表示用: 指定Systemの最終実行時間(秒).
		float GetLastExecutionSeconds(std::size_t Index) const noexcept
		{
			return (Index < m_Systems.size()) ? m_Systems[Index].LastExecutionSeconds.count() : -1.0f;
		}

		const std::string& GetSystemName(std::size_t Index) const noexcept { return m_Systems[Index].Name; }

	private:
		struct Entry
		{
			std::string                     Name;
			SystemFn                        System;
			std::chrono::duration<float>    LastExecutionSeconds{};
		};

		std::vector<Entry> m_Systems;
	};

} // namespace ECS
