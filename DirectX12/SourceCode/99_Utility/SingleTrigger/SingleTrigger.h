#pragma once

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2024/09/10.
* @brief     : 処理を一度だけ実行し、条件を満たすと再実行可能にする.
**********************************************************************************/
class SingleTrigger final
{
public:
	SingleTrigger() noexcept
		: m_IsTriggered{ false }
	{
	}

	/**********************************************************
	* @brief     : 未実行なら処理し、実行済みなら解除条件を確認する.
	* @param[in] : OnceFunc 一度だけ実行する処理.
	* @param[in] : Reset    再実行を許可する条件.
	**********************************************************/
	template<typename Once, typename ResetFunc>
	void CheckAndTrigger(Once OnceFunc, ResetFunc Reset)
	{
		if (!m_IsTriggered)
		{
			m_IsTriggered = true;
			OnceFunc();
		}
		else if (Reset())
		{
			m_IsTriggered = false;
		}
	}

private:
	bool m_IsTriggered; // 実行済みか.
};
