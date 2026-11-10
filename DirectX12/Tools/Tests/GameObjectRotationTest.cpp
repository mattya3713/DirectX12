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

	// 逆方向も最短経路で回転する.
	delta_time = 0.5f;
	pose.Rotation.y = DirectX::XMConvertToRadians(-170.0f);
	object.SetTransform(pose);
	object.RotateToTarget(170.0f, 10.0f);
	if (std::fabs(object.GetTransform().Rotation.y - DirectX::XMConvertToRadians(-175.0f)) > 0.0001f) { return 9; }

	// 目標到達後は行き過ぎない.
	pose.Rotation.y = DirectX::XMConvertToRadians(30.0f);
	object.SetTransform(pose);
	object.RotateToTarget(90.0f, 200.0f);
	if (std::fabs(object.GetTransform().Rotation.y - DirectX::XM_PIDIV2) > 0.0001f) { return 10; }
	object.RotateToTarget(90.0f, 200.0f);
	if (std::fabs(object.GetTransform().Rotation.y - DirectX::XM_PIDIV2) > 0.0001f) { return 11; }

	// 反対方向ちょうどのときは、既存の負方向へ回転する.
	pose.Rotation.y = 0.0f;
	object.SetTransform(pose);
	object.RotateToTarget(180.0f, 90.0f);
	if (std::fabs(object.GetTransform().Rotation.y + DirectX::XM_PIDIV4) > 0.0001f) { return 14; }
	pose.Rotation.y = DirectX::XM_PIDIV2;
	object.SetTransform(pose);

	// 負の時間と非有限の現在角では更新しない.
	delta_time = -0.5f;
	object.RotateToTarget(0.0f, 10.0f);
	if (std::fabs(object.GetTransform().Rotation.y - DirectX::XM_PIDIV2) > 0.0001f) { return 12; }
	delta_time = 0.5f;
	pose.Rotation.y = (std::numeric_limits<float>::quiet_NaN)();
	object.SetTransform(pose);
	object.RotateToTarget(90.0f, 90.0f);
	if (!std::isnan(object.GetTransform().Rotation.y)) { return 13; }
	return 0;
}
