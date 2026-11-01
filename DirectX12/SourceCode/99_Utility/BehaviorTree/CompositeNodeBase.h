#pragma once

#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include "99_Utility/BehaviorTree/NodeBase.h"

/**********************************************************************************
* @brief     : 複合ノードの基底クラス.
* @pattern   : Composite.
**********************************************************************************/

class CompositeNodeBase : public NodeBase
{
public:
	~CompositeNodeBase() override = default;

	// 子ノードを追加する.
	void AdoptChild(std::unique_ptr<NodeBase> upChild)
	{
		if (upChild) { m_upChildren.push_back(std::move(upChild)); }
	}

	// 子ノードを生成する.
	template<typename T, typename... TArgs>
	T& AddChild(TArgs&&... Args)
	{
		static_assert(std::is_base_of_v<NodeBase, T>);

		std::unique_ptr<T> upChild{ std::make_unique<T>(std::forward<TArgs>(Args)...) };
		T& refChild{ *upChild };
		m_upChildren.push_back(std::move(upChild));

		return refChild;
	}

	// 子ノード数を取得する.
	std::size_t GetChildCount() const noexcept { return m_upChildren.size(); }

	// 全子ノードの評価状態と再開位置を初期化する.
	void Reset() override
	{
		for (const std::unique_ptr<NodeBase>& upChild : m_upChildren) { upChild->Reset(); }

		m_ActiveIndex = 0u;
	}

protected:
	// Running中は同じ子から再開する.
	NodeStatus TickChildren(NodeStatus StopStatus, NodeStatus CompletedStatus)
	{
		while (m_ActiveIndex < m_upChildren.size())
		{
			const NodeStatus status{ m_upChildren[m_ActiveIndex]->Tick() };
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

	// 現在評価中の子のインデックス(Running時の再開位置).
	std::size_t m_ActiveIndex = 0u;

	// 子ノード列(所有).
	std::vector<std::unique_ptr<NodeBase>> m_upChildren;
};
