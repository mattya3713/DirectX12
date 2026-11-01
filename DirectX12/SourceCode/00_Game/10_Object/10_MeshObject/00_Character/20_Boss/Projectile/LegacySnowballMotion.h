#pragma once

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

struct LegacySnowballMotion final
{
	static constexpr float Space = 1.36f / 3.0f;
	static constexpr float FlightSeconds = 1.5f;
	static constexpr float ReturnSeconds = 1.0f;
	static constexpr float FadeSeconds = 2.0f;
	static constexpr float SpawnHeight = 5.0f * Space;
	static constexpr float GroundHeight = 1.0f * Space;
	static constexpr float FallSpeed = 50.0f * Space;
	static constexpr float MeshScale = 0.3f * Space;
	// nomalの原点は球の底面、モデル半径は25.
	static constexpr float Radius = 25.0f * MeshScale;
	static constexpr float Height = 2.0f * Radius;
	static constexpr float ColliderOffset = Radius;
	static constexpr float Amount = 2.0f;

	static bool IsFinite(const DirectX::XMFLOAT3& Value) noexcept
	{
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
	}
	static DirectX::XMFLOAT3 Flight(const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& Target, float Elapsed) noexcept
	{
		const float t = std::clamp(Elapsed / FlightSeconds, 0.0f, 1.0f);
		const float u = 1.0f - t;
		const DirectX::XMFLOAT3 control{(Start.x+Target.x)*0.5f, (Start.y+Target.y)*0.5f+10.0f*Space, (Start.z+Target.z)*0.5f};
		return {u*u*Start.x + 2.0f*u*t*control.x + t*t*Target.x,
			u*u*Start.y + 2.0f*u*t*control.y + t*t*Target.y,
			u*u*Start.z + 2.0f*u*t*control.z + t*t*Target.z};
	}
	static DirectX::XMFLOAT3 Return(const DirectX::XMFLOAT3& From, const DirectX::XMFLOAT3& Spawn, float Elapsed) noexcept
	{
		const float t = std::clamp(Elapsed / ReturnSeconds, 0.0f, 1.0f);
		return {From.x+(Spawn.x-From.x)*t, From.y+(Spawn.y-From.y)*t, From.z+(Spawn.z-From.z)*t};
	}
	static float Opacity(float FadeElapsed) noexcept
	{
		return 1.0f - std::clamp(FadeElapsed / FadeSeconds, 0.0f, 1.0f);
	}
};
