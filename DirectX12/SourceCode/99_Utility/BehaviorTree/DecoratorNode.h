#pragma once

#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

#include "99_Utility/BehaviorTree/NodeBase.h"
#include "99_Utility/BehaviorTree/NodeStatus.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 子ノードの評価結果を変換する.
* @pattern   : Decorator.
**********************************************************************************/

class DecoratorNode final : public NodeBase
{
public:
	// 変換種別.
	enum class Mode : uint8_t
	{
		Invert        = 0, // SuccessとFailureを反転.
		AlwaysSucceed = 1, // FailureをSuccessへ変換.
		Retry         = 2, // 上限回数まで失敗を再試行.
		_MAX          = 3, // 変換種別の数.
	};

public:
	/**********************************************************
	* @brief     : 子ノードの結果変換を設定する.
	* @param[in] : TransformMode 結果の変換方法.
	* @param[in] : MaxRetry      失敗回数上限(0・1は最初の失敗で終了).
	**********************************************************/
	explicit DecoratorNode(Mode TransformMode = Mode::Invert, std::uint32_t MaxRetry = 1u) noexcept
		: NodeBase		{ }
		, m_upChild		{ }
		, m_Mode		{ TransformMode }
		, m_MaxRetry	{ MaxRetry }
		, m_RetryCount	{ 0u }
	{
	}

	~DecoratorNode() noexcept override = default;

	/**********************************************************
	* @brief     : 子ノードを生成して設定する.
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

	// 子の評価結果を変換.
	NodeStatus Tick() override
	{
		if (!m_upChild) { return NodeStatus::Failure; }

		const NodeStatus status{ m_upChild->Tick() };

		switch (m_Mode)
		{
		case Mode::Invert:
			if (status == NodeStatus::Success) { return NodeStatus::Failure; }
			if (status == NodeStatus::Failure) { return NodeStatus::Success; }
			break;

		case Mode::AlwaysSucceed:
			if (status == NodeStatus::Failure) { return NodeStatus::Success; }
			break;

		case Mode::Retry:
			// 失敗回数が上限に達したら、子と回数を初期化.
			if (status == NodeStatus::Failure)
			{
				if (++m_RetryCount >= m_MaxRetry)
				{
					Reset();

					return NodeStatus::Failure;
				}

				return NodeStatus::Running; // 上限に達するまで再試行を継続.
			}
			break;

		default: break;
		}

		return status;
	}

	// 子の評価状態とリトライ回数を初期化.
	void Reset() override
	{
		if (m_upChild) { m_upChild->Reset(); }

		m_RetryCount = 0u;
	}

	// 子ノードの設定(所有権を受け取る).
	void SetChild(std::unique_ptr<NodeBase> Child) noexcept { m_upChild = std::move(Child); }

private:
	std::unique_ptr<NodeBase> m_upChild; // 所有する子ノード.

	Mode			m_Mode;			// 変換種別.
	std::uint32_t	m_MaxRetry;		// Retryの失敗回数上限.
	std::uint32_t	m_RetryCount;	// 現在の失敗回数.
};
