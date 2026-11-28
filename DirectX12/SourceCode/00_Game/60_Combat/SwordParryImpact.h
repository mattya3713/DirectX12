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
	static constexpr float CLASH_HOLD_SECONDS{ 0.045f }; // 刃が当たった姿勢を止める実時間.
	DirectX::XMFLOAT3 Point;
	DirectX::XMFLOAT3 Side;
	float FrameFraction;
	float BossClipSeconds;
	float PlayerClipSeconds;
	std::uint32_t AttackId;
};
