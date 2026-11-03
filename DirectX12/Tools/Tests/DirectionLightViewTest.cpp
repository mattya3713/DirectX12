#include <cmath>
#include "10_Ggraphic/20_Render/Light/DirectionLight.h"

bool IsValidView(const DirectX::XMMATRIX& Matrix)
{
	DirectX::XMFLOAT4X4 values{};
	DirectX::XMStoreFloat4x4(&values, Matrix);
	for (int row = 0; row < 4; ++row) {
		for (int column = 0; column < 4; ++column) {
			if (!std::isfinite(values.m[row][column])) { return false; }
		}
	}
	const float determinant = DirectX::XMVectorGetX(DirectX::XMMatrixDeterminant(Matrix));
	return std::isfinite(determinant) && std::fabs(determinant) > 0.99f;
}

int main()
{
	DirectionLight light{};
	if (!IsValidView(light.GetLightViewMatrix())) { return 1; }
	const DirectX::XMVECTOR center = DirectX::XMVectorSet(0.0f, 0.0f, 4.0f, 0.0f);
	const DirectX::XMVECTOR direction = DirectX::XMLoadFloat3(&light.GetDirection());
	const DirectX::XMVECTOR eye = DirectX::XMVectorSubtract(center, DirectX::XMVectorScale(direction, 25.0f));
	const DirectX::XMMATRIX previous = DirectX::XMMatrixLookAtLH(eye, center, DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
	const DirectX::XMMATRIX current = light.GetLightViewMatrix();
	for (int row = 0; row < 4; ++row) {
		if (!DirectX::XMVector4NearEqual(previous.r[row], current.r[row], DirectX::XMVectorReplicate(1e-6f))) { return 5; }
	}
	light.SetDirection({ 0.0f, 1.0f, 0.0f });
	if (!IsValidView(light.GetLightViewMatrix())) { return 2; }
	light.SetDirection({ 0.0f, -1.0f, 0.0f });
	if (!IsValidView(light.GetLightViewMatrix())) { return 3; }
	light.SetDirection({ 0.001f, 1.0f, 0.0f });
	if (!IsValidView(light.GetLightViewMatrix())) { return 4; }
	light.SetDirection({ 0.000001f, -1.0f, 0.0f });
	return IsValidView(light.GetLightViewMatrix()) ? 0 : 6;
}
