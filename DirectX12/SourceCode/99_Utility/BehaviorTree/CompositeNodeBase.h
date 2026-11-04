#pragma once

#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include "99_Utility/BehaviorTree/NodeBase.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 複合ノードの基底クラス.
* @pattern   : Composite.
**********************************************************************************/

class CompositeNodeBase : public NodeBase
{
public:
	CompositeNodeBase() noexcept
		: NodeBase		{ }
		, m_ActiveIndex	{ 0u }
		, m_Children		{ }
	{
	}
	~CompositeNodeBase() noexcept override = default;

	// 子ノードの所有権を受け取って末尾へ追加.
	void AdoptChild(std::unique_ptr<NodeBase> Child)
	{
		if (Child) { m_Children.push_back(std::move(Child)); }
	}

	/**********************************************************
	* @brief     : 子ノードを生成して末尾へ追加する.
	* @param[in] : Args 子ノードのコンストラクタ引数.
	* @return    : T&   追加した子ノードへの参照.
	**********************************************************/
	template<typename T, typename... TArgs>
	T& AddChild(TArgs&&... Args)
	{
		static_assert(std::is_base_of_v<NodeBase, T>);

		std::unique_ptr<T> up_child{ std::make_unique<T>(std::forward<TArgs>(Args)...) };
		T& child{ *up_child };
		m_Children.push_back(std::move(up_child));

		return child;
	}

	// 子ノードの評価状態と再開位置を初期化.
	void Reset() override
	{
		for (const std::unique_ptr<NodeBase>& child : m_Children) { child->Reset(); }

		m_ActiveIndex = 0u;
	}

	// 子ノード数の設定.
	std::size_t GetChildCount() const noexcept { return m_Children.size(); }

protected:
	/**********************************************************
	* @brief     : Running中の子から順に評価する.
	* @param[in] : StopStatus      評価を打ち切る結果.
	* @param[in] : CompletedStatus 全ての子を通過したときの結果.
	* @return    : NodeStatus      継続中、打ち切り、または完了結果.
	**********************************************************/
	NodeStatus TickChildren(NodeStatus StopStatus, NodeStatus CompletedStatus)
	{
		while (m_ActiveIndex < m_Children.size())
		{
			const NodeStatus status{ m_Children[m_ActiveIndex]->Tick() };
			if (status == NodeStatus::Running) { return status; }
			if (status == StopStatus)
			{
				m_ActiveIndex = 0u;
				return status;
			}

			++m_ActiveIndex;
		}

		m_ActiveIndex = 0u;
		return CompletedStatus;
	}

protected:
	std::size_t m_ActiveIndex; // Running時の再開位置.

	std::vector<std::unique_ptr<NodeBase>> m_Children; // 所有する子ノード列.
};
