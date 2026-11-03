#pragma once

#include <cstddef>
#include <vector>
#include "Any.h"

/**********************************************************************************
* @author	: mattya3713.
* @date	  : 2024/09/10.
* @brief	 : シーン間で受け渡す値の保管.
**********************************************************************************/

class Buffer
{
public:
	Buffer() noexcept : m_Buffers {} {}
	~Buffer() = default;

	// バッファを追加.
	void AddBuffer(Any buffer);

	// バッファ消去.
	void ClearBuffer();

	// バッファ取得.
	const Any& GetBuffer(std::size_t index) const;

private:
	std::vector<Any> m_Buffers; // 保持する値.
};