#pragma once

#include <cmath>

struct LegacyBossLaser final
{
	struct Shape
	{
		float Radius = 0.0f;
		float Height = 0.0f;
		float ForwardOffset = 0.0f;
		bool Active = false;
	};

	static Shape Sample(float FireElapsed, float FireDuration, bool IncludeBoundaries = false) noexcept
	{
		Shape shape{};
		if (!std::isfinite(FireElapsed) || !std::isfinite(FireDuration) || FireDuration <= 0.0f ||
			FireElapsed < 0.0f || FireElapsed > FireDuration ||
			(!IncludeBoundaries && (FireElapsed == 0.0f || FireElapsed == FireDuration))) { return shape; }
		constexpr float space = 1.36f / 3.0f;
		const float progress = FireElapsed / FireDuration;
		shape.Radius = 5.0f * progress * space;
		shape.Height = 40.0f * space;
		// 旧モデルの正面は-Z、現行のゲーム座標では+Z.
		shape.ForwardOffset = (150.0f * progress - 35.0f) * space;
		shape.Active = true;
		return shape;
	}
};
