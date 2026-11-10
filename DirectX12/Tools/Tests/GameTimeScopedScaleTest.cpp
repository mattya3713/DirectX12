#include <chrono>
#include <memory>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <thread>
#include <type_traits>

#include <Windows.h>

// privateメンバを検証用に公開する. 標準ヘッダーは必ずこの前に読み込む.
#define private public
#include "00_Game/00_GameLoop/Time/GameTime.h"
#undef private

#include "99_Utility/ServiceLocator/ServiceLocator.h"



namespace
{
	// 現在スレッドのスコープ内倍率を取得.
	float CurrentScale()
	{
		return GameTime::GetDeltaTime();
	}
}

int main()
{
	GameTime time{};
	time.m_DeltaTime = 1.0f;
	ServiceLocator::Provide(&time);
	static_assert(!std::is_copy_constructible<GameTime>::value, "GameTime must not be copy constructible.");
	static_assert(!std::is_copy_assignable<GameTime>::value, "GameTime must not be copy assignable.");
	static_assert(!std::is_move_constructible<GameTime>::value, "GameTime must not be move constructible.");
	static_assert(!std::is_move_assignable<GameTime>::value, "GameTime must not be move assignable.");
	static_assert(!std::is_copy_constructible<GameTime::ScopedDeltaScale>::value, "ScopedDeltaScale must not be copy constructible.");
	static_assert(!std::is_copy_assignable<GameTime::ScopedDeltaScale>::value, "ScopedDeltaScale must not be copy assignable.");
	static_assert(!std::is_move_constructible<GameTime::ScopedDeltaScale>::value, "ScopedDeltaScale must not be move constructible.");
	static_assert(!std::is_move_assignable<GameTime::ScopedDeltaScale>::value, "ScopedDeltaScale must not be move assignable.");

	if (CurrentScale() != 1.0f) { return 1; }

	// 入れ子の倍率は乗算で重なる.
	{
		GameTime::ScopedDeltaScale scope2x(2.0f);
		if (CurrentScale() != 2.0f) { return 2; }
		{
			GameTime::ScopedDeltaScale scope3x(3.0f);
			if (CurrentScale() != 6.0f) { return 3; }
		}
		if (CurrentScale() != 2.0f) { return 4; }
	}
	if (CurrentScale() != 1.0f) { return 5; }

	// 無効値は適用されず現在の倍率を維持する.
	{
		GameTime::ScopedDeltaScale scope2x(2.0f);
		const float inf = (std::numeric_limits<float>::infinity)();
		const float nan = (std::numeric_limits<float>::quiet_NaN)();
		{
			GameTime::ScopedDeltaScale zero(0.0f);
			if (CurrentScale() != 2.0f) { return 6; }
		}
		{
			GameTime::ScopedDeltaScale negative(-1.0f);
			if (CurrentScale() != 2.0f) { return 7; }
		}
		{
			GameTime::ScopedDeltaScale nan_scope(nan);
			if (CurrentScale() != 2.0f) { return 8; }
		}
		{
			GameTime::ScopedDeltaScale positive_infinity(inf);
			if (CurrentScale() != 2.0f) { return 9; }
		}
		{
			GameTime::ScopedDeltaScale negative_infinity(-inf);
			if (CurrentScale() != 2.0f) { return 10; }
		}
		// 無効値の破棄後も適用前の倍率へ戻る.
		if (CurrentScale() != 2.0f) { return 11; }
	}
	if (CurrentScale() != 1.0f) { return 12; }

	// 乗算オーバーフローは無視される.
	{
		GameTime::ScopedDeltaScale max_scope((std::numeric_limits<float>::max)());
		if (CurrentScale() != (std::numeric_limits<float>::max)()) { return 13; }
		{
			GameTime::ScopedDeltaScale overflow(2.0f);
			if (!std::isfinite(CurrentScale())) { return 14; }
			if (CurrentScale() != (std::numeric_limits<float>::max)()) { return 15; }
		}
		if (CurrentScale() != (std::numeric_limits<float>::max)()) { return 16; }
	}
	if (CurrentScale() != 1.0f) { return 17; }

	// 乗算アンダーフローも無視される.
	{
		GameTime::ScopedDeltaScale minimum_scope((std::numeric_limits<float>::denorm_min)());
		if (CurrentScale() != (std::numeric_limits<float>::denorm_min)()) { return 18; }
		{
			GameTime::ScopedDeltaScale underflow(0.5f);
			if (CurrentScale() <= 0.0f) { return 19; }
			if (CurrentScale() != (std::numeric_limits<float>::denorm_min)()) { return 20; }
		}
		if (CurrentScale() != (std::numeric_limits<float>::denorm_min)()) { return 21; }
	}
	if (CurrentScale() != 1.0f) { return 22; }

	// 例外で抜けても適用前の倍率へ戻る.
	try
	{
		GameTime::ScopedDeltaScale scope4x(4.0f);
		if (CurrentScale() != 4.0f) { return 23; }
		throw std::runtime_error("restore check");
	}
	catch (const std::runtime_error&)
	{
		if (CurrentScale() != 1.0f) { return 24; }
	}
	if (CurrentScale() != 1.0f) { return 25; }

	// 別スレッドは独立した倍率を持つ.
	{
		GameTime::ScopedDeltaScale scope8x(8.0f);
		if (CurrentScale() != 8.0f) { return 26; }

		float other_thread_scale{ 0.0f };
		std::thread other([&other_thread_scale]()
			{
				other_thread_scale = GameTime::GetDeltaTime();
				if (other_thread_scale != 1.0f) { other_thread_scale = -2.0f; return; }
				GameTime::ScopedDeltaScale other_scope(0.25f);
				if (GameTime::GetDeltaTime() != 0.25f) { other_thread_scale = -1.0f; return; }
				other_thread_scale = GameTime::GetDeltaTime();
			});
		other.join();

		if (other_thread_scale != 0.25f) { return 27; }
		if (CurrentScale() != 8.0f) { return 28; }
	}
	if (CurrentScale() != 1.0f) { return 29; }

	ServiceLocator::Provide<GameTime>(nullptr);
	return 0;
}
