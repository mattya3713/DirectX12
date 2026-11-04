#include <cmath>
#include <limits>
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/00_Base/GameObject.h"

namespace { float delta_time{ 0.5f }; }
float GameTime::GetDeltaTime() noexcept { return delta_time; }

int main()
{
	GameObject object{};
	object.RotateToTarget(90.0f, 90.0f);
	if (std::fabs(object.GetTransform().Rotation.y - DirectX::XM_PIDIV4) > 0.0001f) { return 1; }
	object.RotateToTarget(90.0f, 90.0f);
	if (std::fabs(object.GetTransform().Rotation.y - DirectX::XM_PIDIV2) > 0.0001f) { return 2; }
	Transform pose{};
	pose.Rotation.y = DirectX::XMConvertToRadians(170.0f);
	object.SetTransform(pose);
	object.RotateToTarget(-170.0f, 10.0f);
	if (std::fabs(object.GetTransform().Rotation.y - DirectX::XMConvertToRadians(175.0f)) > 0.0001f) { return 3; }
	const float old = object.GetTransform().Rotation.y;
	object.RotateToTarget((std::numeric_limits<float>::infinity)(), 10.0f);
	if (object.GetTransform().Rotation.y != old) { return 4; }
	object.RotateToTarget(0.0f, -10.0f);
	if (object.GetTransform().Rotation.y != old) { return 5; }
	object.RotateToTarget(0.0f, (std::numeric_limits<float>::infinity)());
	if (object.GetTransform().Rotation.y != old) { return 7; }
	delta_time = 0.0f;
	object.RotateToTarget(0.0f, 10.0f);
	if (object.GetTransform().Rotation.y != old) { return 8; }
	delta_time = (std::numeric_limits<float>::quiet_NaN)();
	object.RotateToTarget(0.0f, 10.0f);
	if (object.GetTransform().Rotation.y != old) { return 6; }
	return 0;
}
