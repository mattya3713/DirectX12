#pragma once

#include <functional>
#include <utility>

#include "99_Utility/BehaviorTree/NodeBase.h"
#include "99_Utility/BehaviorTree/NodeStatus.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 登録した処理を実行する末端ノード.
* @pattern   : Composite.
**********************************************************************************/

class ActionNode final : public NodeBase
{
public:
	explicit ActionNode(std::function<NodeStatus()> Func) noexcept
		: m_Func	{ std::move(Func) }
	{
	}

	~ActionNode() noexcept override = default;

	// 処理を実行し、未登録ならFailureを返す.
	NodeStatus Tick() override
	{
		if (!m_Func) { return NodeStatus::Failure; }

		return m_Func();
	}

private:
	std::function<NodeStatus()> m_Func; // 末端で実行する処理.
};
