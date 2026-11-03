#pragma once

#include "99_Utility/BehaviorTree/NodeStatus.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : Behavior Treeのノード基底クラス.
* @pattern   : Composite.
**********************************************************************************/

class NodeBase
{
public:
	NodeBase() noexcept = default;
	virtual ~NodeBase() noexcept = default;

	NodeBase(const NodeBase&)            = delete;
	NodeBase& operator=(const NodeBase&) = delete;
	NodeBase(NodeBase&&)                 = delete;
	NodeBase& operator=(NodeBase&&)      = delete;

	// ノードを評価.
	virtual NodeStatus Tick() = 0;

	// 評価状態を初期化.
	virtual void Reset() {}
};
