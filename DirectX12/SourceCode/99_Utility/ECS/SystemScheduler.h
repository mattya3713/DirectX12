#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <stdexcept>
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
		SystemScheduler() : m_Systems{ }, m_IsRunning{ false } {}
		SystemScheduler(const SystemScheduler&) = delete;
		SystemScheduler& operator=(const SystemScheduler&) = delete;

		/**********************************************************
		* @brief     : Systemを登録する. 実行中は例外を送出する.
		* @param[in] : Name   System名.
		* @param[in] : System 実行する処理.
		* @return    : std::size_t 登録順のインデックス.
		**********************************************************/
		std::size_t Add(const std::string& Name, SystemFn System)
		{
			if (m_IsRunning) { throw std::logic_error("Cannot add a system while running"); }
			m_Systems.push_back({ Name, std::move(System), std::chrono::duration<float>::zero() });
			return m_Systems.size() - 1;
		}

		/**********************************************************
		* @brief        : 登録順に実行する. 再入時は例外を送出する.
		*                : Systemが例外を送出した場合は以降のSystemを実行せず伝播し、
		*                : 実行中断後も再度実行できる.
		* @param[in,out]: World 更新するWorld.
		* @param[in]    : DeltaTime 経過時間(秒).
		**********************************************************/
		void Run(World& World, float DeltaTime)
		{
			if (m_IsRunning) { throw std::logic_error("System scheduler is already running"); }
			struct RunGuard final
			{
				bool& IsRunning;
				~RunGuard() { IsRunning = false; }
			};
			m_IsRunning = true;
			RunGuard guard{ m_IsRunning };
			for (Entry& entry : m_Systems)
			{
				if (!entry.System) { continue; }

				const auto start{ std::chrono::steady_clock::now() };
				entry.System(World, DeltaTime);
				const auto end{ std::chrono::steady_clock::now() };

				entry.LastExecutionSeconds = std::chrono::duration<float>(end - start);
			}
		}

		// 全Systemを解放する. 実行中は例外を送出する.
		void Shutdown()
		{
			if (m_IsRunning) { throw std::logic_error("Cannot clear systems while running"); }
			m_Systems.clear();
		}

		std::size_t Count() const noexcept { return m_Systems.size(); }

		// デバッグ表示用: 指定Systemの最終実行時間(秒).
		float GetLastExecutionSeconds(std::size_t Index) const noexcept
		{
			return (Index < m_Systems.size()) ? m_Systems[Index].LastExecutionSeconds.count() : -1.0f;
		}

		// System名の設定. 範囲外なら空文字列を返す.
		const std::string& GetSystemName(std::size_t Index) const noexcept
		{
			static const std::string empty{};
			return Index < m_Systems.size() ? m_Systems[Index].Name : empty;
		}

	private:
		/**********************************************************************************
		* @author    : mattya3713.
		* @date      : 2026/08/23.
		* @brief     : 登録されたSystemの実行情報.
		**********************************************************************************/
		struct Entry final
		{
			std::string Name;   // System名.
			SystemFn    System; // 登録された実行処理.
			std::chrono::duration<float> LastExecutionSeconds{}; // 最終実行時間(秒).
		};

		std::vector<Entry> m_Systems; // 登録順のSystem.
		bool m_IsRunning; // Systemを実行中か.
	};

} // namespace ECS
