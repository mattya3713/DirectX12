#pragma once

#include <d3d12.h>

/**********************************************************
* @brief     : COMMON状態のCPU書き込み可能な2Dテクスチャへ書き込む.
* @param[out]: pTexture 書き込み先のテクスチャ.
* @param[in] : pPixels  書き込む画素のデータ.
* @param[in] : RowPitch 1行のバイト数.
* @param[in] : SlicePitch 書き込むデータ全体のバイト数.
* @param[in] : pRegion 書き込む範囲. nullptrなら全体.
* @return    : HRESULT マップまたは書き込みの結果.
**********************************************************/
inline HRESULT WriteCpuTexture2D(ID3D12Resource* pTexture, const void* pPixels, UINT RowPitch, UINT SlicePitch,
	const D3D12_BOX* pRegion) noexcept
{
	const D3D12_RANGE read_range{ 0, 0 };
	const HRESULT map_result = pTexture->Map(0, &read_range, nullptr);
	if (FAILED(map_result)) { return map_result; }

	const HRESULT write_result = pTexture->WriteToSubresource(0, pRegion, pPixels, RowPitch, SlicePitch);
	pTexture->Unmap(0, nullptr);
	return write_result;
}
