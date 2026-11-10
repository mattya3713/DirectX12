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
		HandlerPtr handler{ std::make_shared<HandlerFunc>(
			[Handler = std::move(Handler)](const void* p_event) {
				Handler(*static_cast<const TEvent*>(p_event));
			}) };
		m_Handlers[std::type_index(typeid(TEvent))].push_back(std::move(handler));
	}

	// 配信開始時点のリストをコピーするスナップショット方式.
	// 配信中の購読/購読解除は、次回以降の配信にのみ反映される.
	template<typename TEvent>
	void Publish(const TEvent& Event)
	{
		const auto it{ m_Handlers.find(std::type_index(typeid(TEvent))) };
		if (it == m_Handlers.end()) { return; }

		const HandlerList handlers{ it->second };
		for (const auto& handler : handlers)
		{
			(*handler)(&Event);
		}
	}

	// 指定したイベント型の購読をすべて解除する.
	template<typename TEvent>
	void UnsubscribeAll()
	{
		m_Handlers.erase(std::type_index(typeid(TEvent)));
	}

private:
	// 型消去済みハンドラとその共有ポインタ、イベント型別の登録リスト.
	using HandlerFunc = std::function<void(const void*)>;
	using HandlerPtr  = std::shared_ptr<HandlerFunc>;
	using HandlerList = std::vector<HandlerPtr>;

	std::unordered_map<std::type_index, HandlerList> m_Handlers; // イベント型ごとの購読処理.
};
