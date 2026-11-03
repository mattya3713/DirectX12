#pragma once

#include <functional>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 即時配信用のイベントバス(シングルスレッド).
* @pattern   : Observer.
**********************************************************************************/

class EventBus final
{
public:
	EventBus() : m_Handlers{ } {}
	~EventBus() = default;

	EventBus(const EventBus&)            = delete;
	EventBus& operator=(const EventBus&) = delete;
	EventBus(EventBus&&)                 = delete;
	EventBus& operator=(EventBus&&)      = delete;

	// 同じハンドラを複数登録した場合も、登録回数分呼び出す.
	template<typename TEvent>
	void Subscribe(std::function<void(const TEvent&)> Handler)
	{
		auto handler = std::make_shared<std::function<void(const void*)>>(
			[Handler = std::move(Handler)](const void* p_event) {
				Handler(*static_cast<const TEvent*>(p_event));
			});
		m_Handlers[std::type_index(typeid(TEvent))].push_back(std::move(handler));
	}

	// 配信中に購読解除されても、今回のハンドラを保持する.
	template<typename TEvent>
	void Publish(const TEvent& Event)
	{
		const auto it = m_Handlers.find(std::type_index(typeid(TEvent)));
		if (it == m_Handlers.end()) { return; }

		const auto handlers = it->second;
		for (const auto& handler : handlers)
		{
			(*handler)(&Event);
		}
	}

	template<typename TEvent>
	void UnsubscribeAll()
	{
		m_Handlers.erase(std::type_index(typeid(TEvent)));
	}

private:
	std::unordered_map<std::type_index, std::vector<std::shared_ptr<std::function<void(const void*)>>>> m_Handlers; // イベント型ごとの購読処理.
};
