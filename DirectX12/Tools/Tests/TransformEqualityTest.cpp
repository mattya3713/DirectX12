// Transformの近似比較を確認する.
#include "99_Utility/Transform/Transform.h"
#include <limits>

int main()
{
	Transform a{};
	Transform b{};
	const float epsilon{ std::numeric_limits<float>::epsilon() };
	b.Position.x = epsilon;
	if (!(a == b) || a != b) { return 1; }
	b.Position.x = epsilon * 2.0f;
	if (a == b || !(a != b)) { return 2; }
	b = a;
	b.Rotation.y = epsilon * 2.0f;
	if (a == b) { return 3; }
	b = a;
	b.Scale.z = 1.0f + epsilon * 2.0f;
	if (a == b) { return 4; }
	return 0;
}
