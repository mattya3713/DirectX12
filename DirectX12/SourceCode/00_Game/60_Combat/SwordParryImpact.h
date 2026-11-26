#pragma once

#include <cstdint>
#include <DirectXMath.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/27.
* @brief     : 実戦で測った刀の接触を演出へ渡す.
**********************************************************************************/
struct SwordParryImpact final
{
	DirectX::XMFLOAT3 Point;
	DirectX::XMFLOAT3 Side;
	float FrameFraction;
	float BossClipSeconds;
	float PlayerClipSeconds;
	std::uint32_t AttackId;
};
