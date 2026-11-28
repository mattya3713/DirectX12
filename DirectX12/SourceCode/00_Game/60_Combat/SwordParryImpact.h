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
	static constexpr float IMPACT_STOP_SECONDS{ 0.070f }; // 接触した姿勢を見せる時間.
	static constexpr float BRACE_SECONDS{ 0.240f };       // 止めのあと刀を押し込む時間.
	static constexpr float CLASH_HOLD_SECONDS{ 0.345f };  // 接触から弾きへ移る時刻.
	static constexpr float REBOUND_SECONDS{ 0.205f };    // 弾いた刃と腕が落ち着くまでの時間.
	DirectX::XMFLOAT3 Point;
	DirectX::XMFLOAT3 Side;
	float FrameFraction;
	float BossClipSeconds;
	float PlayerClipSeconds;
	std::uint32_t AttackId;
};
