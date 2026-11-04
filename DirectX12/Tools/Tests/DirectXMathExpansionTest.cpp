#include "../../SourceCode/99_Utility/DirectXMath/DirectXMathExpansion.h"

#include <array>
#include <limits>

int main()
{
	const DirectX::XMFLOAT3 a{ 2.0f, 4.0f, 6.0f };
	const DirectX::XMFLOAT3 b{ 1.0f, 2.0f, 3.0f };
	if (!MathExpansion::NearlyEqual(a + b, DirectX::XMFLOAT3{ 3.0f, 6.0f, 9.0f })) { return 1; }
	if (!MathExpansion::NearlyEqual(a - b, b) || !MathExpansion::NearlyEqual(a * b, DirectX::XMFLOAT3{ 2.0f, 8.0f, 18.0f })) { return 2; }
	if (!MathExpansion::NearlyEqual(a / 2.0f, b) || !MathExpansion::NearlyEqual(2.0f * b, a)) { return 3; }
	DirectX::XMFLOAT3 result{ a };
	result += b; result -= b; result *= b; result /= 2.0f;
	if (!MathExpansion::NearlyEqual(result, DirectX::XMFLOAT3{ 1.0f, 4.0f, 9.0f })) { return 4; }
	const std::array<float, 3> values{ 7.0f, 8.0f, 9.0f };
	SetFromSpan(result, values);
	if (!MathExpansion::NearlyEqual(result, DirectX::XMFLOAT3{ 7.0f, 8.0f, 9.0f })) { return 5; }
	if (!MathExpansion::NearlyEqual(1.0f, 1.125f, 0.125f) || MathExpansion::NearlyEqual(1.0f, 1.25f, 0.125f)) { return 6; }
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float inf = std::numeric_limits<float>::infinity();
	if (MathExpansion::NearlyEqual(nan, nan) || MathExpansion::NearlyEqual(inf, inf)) { return 7; }
	const DirectX::XMFLOAT3 nanVector{ nan, 0.0f, 0.0f };
	if (!(nanVector != nanVector) || nanVector == nanVector) { return 8; }
	return 0;
}
