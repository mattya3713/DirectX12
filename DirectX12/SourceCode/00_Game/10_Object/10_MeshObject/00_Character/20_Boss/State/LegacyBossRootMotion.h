#pragma once

#include "99_Utility/Math/Easing/Easing.h"

#include <algorithm>
#include <cmath>

struct LegacyBossRootMotion final
{
	static float Delta(float PreviousElapsed, float Elapsed, float Start, float Duration,
		float Distance, MyEasing::Type Easing) noexcept
	{
		if (!std::isfinite(PreviousElapsed) || !std::isfinite(Elapsed) || !std::isfinite(Start) ||
			!std::isfinite(Duration) || !std::isfinite(Distance) || Start < 0.0f || Duration <= 0.0f ||
			Elapsed < PreviousElapsed || Easing < MyEasing::Type::Liner || Easing > MyEasing::Type::InOutBounce)
		{
			return 0.0f;
		}

		// 窓を丸ごと跨ぐtickでも、両端の差で移動量を残す.
		const float previous_u = static_cast<float>(std::clamp(
			(static_cast<double>(PreviousElapsed) - Start) / Duration, 0.0, 1.0));
		const float current_u = static_cast<float>(std::clamp(
			(static_cast<double>(Elapsed) - Start) / Duration, 0.0, 1.0));
		float previous = 0.0f;
		float current = 0.0f;
		if (Easing == MyEasing::Type::InOutBack)
		{
			// 共有版は終点が1へ戻らないため、攻撃移動では正規化した曲線を使う.
			auto position = [Distance](float U) noexcept {
				constexpr float s = 1.70158f * 1.525f;
				const float x = U < 0.5f ? 2.0f * U : 2.0f * U - 2.0f;
				return Distance * (U < 0.5f ? x * x * ((s + 1.0f) * x - s) * 0.5f :
					(x * x * ((s + 1.0f) * x + s) + 2.0f) * 0.5f);
			};
			previous = position(previous_u);
			current = position(current_u);
		}
		else
		{
			MyEasing::UpdateEasing(Easing, previous_u, 1.0f, 0.0f, Distance, previous);
			MyEasing::UpdateEasing(Easing, current_u, 1.0f, 0.0f, Distance, current);
		}
		const float delta = current - previous;
		return std::isfinite(delta) ? delta : 0.0f;
	}
};
