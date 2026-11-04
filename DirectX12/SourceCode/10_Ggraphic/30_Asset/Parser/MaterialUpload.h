#pragma once

#include <cstring>

#include "ModelData.h"

namespace Model {

/**********************************************************
* @brief     : 定数バッファへマテリアルを書き込む.
* @param[out]: pDestination GPU_MATERIAL_SIZEバイトの書き込み先.
* @param[in] : Material     転送するマテリアル.
**********************************************************/
inline void WriteMaterialBuffer(void* pDestination, const MaterialForHLSL& Material) noexcept
{
	static_assert(sizeof(MaterialForHLSL) <= GPU_MATERIAL_SIZE);
	std::memset(pDestination, 0, GPU_MATERIAL_SIZE);
	std::memcpy(pDestination, &Material, sizeof(Material));
}

}
