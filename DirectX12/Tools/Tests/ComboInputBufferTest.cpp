#include <limits>
#include <initializer_list>
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/ComboInputBuffer.h"

int main()
{
	ComboInputBuffer buffer{};
	// 先行入力は期限内に一度だけ消費できる.
	if (buffer.Consume()) { return 1; }
	buffer.Update(0.016f, true);
	buffer.Update(0.1f, false);
	if (!buffer.Consume() || buffer.Consume()) { return 2; }
	// 期限切れの入力は消費できない.
	buffer.Update(0.016f, true);
	buffer.Update(0.12f, false);
	if (buffer.Consume()) { return 3; }
	// 時間停止中は保留時間が減らない.
	buffer.Update(0.016f, true);
	for (int i{ 0 }; i < 100; ++i) { buffer.Update(0.0f, false); }
	if (!buffer.Consume()) { return 4; }
	buffer.Update(0.016f, true);
	buffer.Update(0.1f, true);
	buffer.Update(0.1f, false);
	if (!buffer.Consume()) { return 5; }
	buffer.Update(0.016f, true);
	buffer.Clear();
	if (buffer.Consume()) { return 6; }
	// 無効な経過時間では入力を破棄する.
	for (float delta : { -0.01f, 0.251f, (std::numeric_limits<float>::infinity)(), (std::numeric_limits<float>::quiet_NaN)() }) {
		buffer.Update(0.016f, true);
		buffer.Update(delta, true);
		if (buffer.Consume()) { return 7; }
	}
	buffer.Update(0.25f, true);
	if (!buffer.Consume()) { return 8; }
	return 0;
}
