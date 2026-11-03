#pragma once

#include <cstddef>
#include <vector>
#include "Any.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2024/09/10.
* @brief     : シーン間で受け渡す値の保管.
**********************************************************************************/

class Buffer final
{
public:
	Buffer() noexcept : m_Buffers {} {}
	~Buffer() = default;

	// バッファを追加.
	void AddBuffer(Any buffer);

	// バッファ消去.
	void ClearBuffer() noexcept;

	// 指定した値を取得する. 範囲外なら例外を送出する.
	const Any& GetBuffer(std::size_t index) const;

private:
	std::vector<Any> m_Buffers; // 保持する値.
};