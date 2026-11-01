#pragma once

#include "99_Utility/BehaviorTree/CompositeNodeBase.h"
#include "99_Utility/BehaviorTree/NodeStatus.h"

/**********************************************************************************
* @brief     : シーケンスノード.
* @pattern   : Behavior Tree.
**********************************************************************************/

class SequenceNode final : public CompositeNodeBase
{
public:
	~SequenceNode() override = default;

	// 子を順に実行し、失敗したら終了する.
	NodeStatus Tick() override
	{
		return TickChildren(NodeStatus::Failure, NodeStatus::Success);
	}
};
