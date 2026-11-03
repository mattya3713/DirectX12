#include "99_Utility/Transform/Transform.h"

#include <array>
#include <cmath>
#include <type_traits>

int main()
{
	static_assert(!std::is_convertible_v<DirectX::XMFLOAT3, Transform>);
	const Transform identity{};
	if (identity.Position.x != 0.0f || identity.Rotation.y != 0.0f || identity.Scale.z != 1.0f) { return 1; }
	const std::array<float, 3> position{ 3.0f, 4.0f, 5.0f };
	const std::array<float, 3> rotation{ 0.0f, 0.0f, 0.0f };
	const std::array<float, 3> scale{ 2.0f, 3.0f, 4.0f };
	const Transform transform{ position, rotation, scale };
	DirectX::XMFLOAT3 point{};
	DirectX::XMStoreFloat3(&point, DirectX::XMVector3TransformCoord(
		DirectX::XMVectorSet(1.0f, 1.0f, 1.0f, 1.0f), transform.GetMatrix()));
	if (std::fabs(point.x - 5.0f) > 0.0001f || std::fabs(point.y - 7.0f) > 0.0001f ||
		std::fabs(point.z - 9.0f) > 0.0001f) { return 2; }
	const Transform restored{ (transform + identity) - identity };
	if (restored != transform) { return 3; }
	Transform scaled{ transform };
	scaled *= 2.0f;
	scaled /= 2.0f;
	if (scaled != transform) { return 4; }
	const Transform rotated{ { 3.0f, 4.0f, 5.0f }, { 0.0f, 0.0f, DirectX::XM_PIDIV2 }, { 2.0f, 3.0f, 4.0f } };
	DirectX::XMStoreFloat3(&point, DirectX::XMVector3TransformCoord(
		DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 1.0f), rotated.GetMatrix()));
	if (std::fabs(point.x - 3.0f) > 0.0001f || std::fabs(point.y - 6.0f) > 0.0001f ||
		std::fabs(point.z - 5.0f) > 0.0001f) { return 5; }
	return 0;
}
