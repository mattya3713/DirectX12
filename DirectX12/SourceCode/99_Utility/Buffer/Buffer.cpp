
#include "Buffer.h"

// バッファを追加.
void Buffer::AddBuffer(Any buffer)
{
	m_Buffers.push_back(std::move(buffer));
}

// バッファ消去.
void Buffer::ClearBuffer() noexcept
{
	m_Buffers.clear();
}

// バッファ取得.
const Any& Buffer::GetBuffer(std::size_t index) const
{
	return m_Buffers.at(index);
}