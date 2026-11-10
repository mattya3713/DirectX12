#include <cmath>
#include <limits>
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

int main()
{
	GameTime time{};
	ServiceLocator::Provide(&time);
	GameTime::SetTimeScale(0.5f, 1.0f);
	if (GameTime::GetTimeScale() != 0.5f) { return 1; }
	// 無効な倍率では現在の倍率を維持する.
	GameTime::SetTimeScale((std::numeric_limits<float>::infinity)(), 1.0f);
	if (GameTime::GetTimeScale() != 0.5f) { return 2; }
	// 無効な有効時間なら通常速度へ戻す.
	GameTime::SetTimeScale(0.25f, (std::numeric_limits<float>::infinity)());
	if (GameTime::GetTimeScale() != 1.0f) { return 3; }
	GameTime::SetTimeScale(0.5f, 1.0f);
	GameTime::SetTimeScale((std::numeric_limits<float>::quiet_NaN)(), 1.0f);
	if (GameTime::GetTimeScale() != 0.5f) { return 4; }
	GameTime::SetTimeScale(-1.0f, 1.0f);
	if (GameTime::GetTimeScale() != 0.5f) { return 6; }
	GameTime::SetTimeScale(0.5f, (std::numeric_limits<float>::quiet_NaN)());
	if (GameTime::GetTimeScale() != 1.0f) { return 7; }
	GameTime::SetTimeScale(1.0f, 0.0f);
	if (GameTime::GetTimeScale() != 1.0f) { return 5; }
	ServiceLocator::Provide<GameTime>(nullptr);
	return 0;
}
