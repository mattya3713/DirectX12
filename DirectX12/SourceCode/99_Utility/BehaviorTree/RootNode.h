#pragma once

#include <memory>
#include <type_traits>
#include <utility>

#include "99_Utility/BehaviorTree/NodeBase.h"
#include "99_Utility/BehaviorTree/NodeStatus.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 子ツリーの評価と初期化を行うルートノード.
* @pattern   : Composite.
**********************************************************************************/

class RootNode final : public NodeBase
{
public:
	RootNode() noexcept
		: NodeBase	{ }
		, m_upChild	{ }
	{
	}
	~RootNode() noexcept override = default;

	/**********************************************************
	* @brief     : 子ツリーを生成して設定する.
	* @param[in] : Args 子ノードのコンストラクタ引数.
	* @return    : T&   生成した子への参照(子の置換で無効).
	**********************************************************/
	template<typename T, typename... TArgs>
	T& AddChild(TArgs&&... Args)
	{
		static_assert(std::is_base_of_v<NodeBase, T>);

		m_upChild = std::make_unique<T>(std::forward<TArgs>(Args)...);

		return *static_cast<T*>(m_upChild.get());
	}

	// 子ツリーを評価し、未接続ならFailureを返す.
	NodeStatus Tick() override
	{
		if (!m_upChild) { return NodeStatus::Failure; }

		return m_upChild->Tick();
	}

	// 子ツリーの評価状態を初期化.
	void Reset() override
	{
		if (m_upChild) { m_upChild->Reset(); }
	}

	// 子ノードの設定(所有権を受け取る).
	void SetChild(std::unique_ptr<NodeBase> Child) noexcept { m_upChild = std::move(Child); }

private:
	std::unique_ptr<NodeBase> m_upChild; // ルート直下の子ノード(所有).
};
