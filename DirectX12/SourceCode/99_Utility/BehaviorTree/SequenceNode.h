#pragma once

#include "99_Utility/BehaviorTree/CompositeNodeBase.h"
#include "99_Utility/BehaviorTree/NodeStatus.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : シーケンスノード.
* @pattern   : Composite.
**********************************************************************************/

class SequenceNode final : public CompositeNodeBase
{
public:
	~SequenceNode() noexcept override = default;

	// 子を順に実行し、失敗したら終了する.
	NodeStatus Tick() override
	{
		return TickChildren(NodeStatus::Failure, NodeStatus::Success);
	}
};
