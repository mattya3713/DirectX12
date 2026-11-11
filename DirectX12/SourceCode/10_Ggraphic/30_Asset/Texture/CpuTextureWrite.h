#pragma once

#include <d3d12.h>

/**********************************************************
* @brief     : COMMON状態のCPU書き込み可能な2Dテクスチャを初期化する.
* @param[out]: pTexture 書き込み先のテクスチャ.
* @param[in] : pPixels  全画素のデータ.
* @param[in] : RowPitch 1行のバイト数.
* @param[in] : SlicePitch 画像全体のバイト数.
* @return    : HRESULT マップまたは書き込みの結果.
**********************************************************/
inline HRESULT WriteCpuTexture2D(ID3D12Resource* pTexture, const void* pPixels, UINT RowPitch, UINT SlicePitch) noexcept
{
	const D3D12_RANGE read_range{ 0, 0 };
	const HRESULT map_result = pTexture->Map(0, &read_range, nullptr);
	if (FAILED(map_result)) { return map_result; }

	const HRESULT write_result = pTexture->WriteToSubresource(0, nullptr, pPixels, RowPitch, SlicePitch);
	pTexture->Unmap(0, nullptr);
	return write_result;
}
