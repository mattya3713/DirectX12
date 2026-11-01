#pragma once

#include "99_Utility/BehaviorTree/CompositeNodeBase.h"
#include "99_Utility/BehaviorTree/NodeStatus.h"

/**********************************************************************************
* @brief     : セレクタノード.
* @pattern   : Behavior Tree.
**********************************************************************************/

class SelectorNode final : public CompositeNodeBase
{
public:
	~SelectorNode() override = default;

	// 子を順に実行し、成功したら終了する.
	NodeStatus Tick() override
	{
		return TickChildren(NodeStatus::Success, NodeStatus::Failure);
	}
};
