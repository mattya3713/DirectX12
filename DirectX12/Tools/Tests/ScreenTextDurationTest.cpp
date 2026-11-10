#include <cassert>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>
#include <DirectXMath.h>

#define private public
#include "00_Game/20_UI/ScreenText.h"
#undef private

#include "10_Ggraphic/20_Render/Sprite/TextRenderer.h"
#include "20_Resource/Font/FontLoader.h"

// 描画依存はスタブにして表示時間だけを検証する.
int FontLoader::GetDefaultFont() { return 0; }
float FontLoader::GetLineHeight(int) { return 0.0f; }
void TextRenderer::DrawText2D(int, const std::string&, float, float, float, const DirectX::XMFLOAT4&) {}

int main()
{
	ScreenText text{};
	const float nan { std::numeric_limits<float>::quiet_NaN() };
	const float infinity { std::numeric_limits<float>::infinity() };
	text.Show("test", 0.0f, 0.0f, nan);
	text.Show("test", 0.0f, 0.0f, infinity);
	text.Show("test", 0.0f, 0.0f, -infinity);
	text.Show("test", 0.0f, 0.0f, 0.0f);
	text.ShowWorld("test", {}, nan);
	text.ShowWorld("test", {}, infinity);
	text.ShowWorld("test", {}, -infinity);
	text.ShowWorld("test", {}, 0.0f);
	text.Show("", 0.0f, 0.0f, 1.0f);
	text.ShowWorld("", {}, 1.0f);
	assert(text.m_Entries.empty());
	text.ShowWorld("world", {}, 1.0f);
	assert(text.m_Entries.size() == 1 && text.m_Entries[0].IsWorldPosition);
	text.Clear();
	text.Show("test", 0.0f, 0.0f, 1.0f);
	assert(text.m_Entries.size() == 1);
	text.Update(0.5f);
	assert(text.m_Entries.size() == 1);
	for (float invalid : { nan, infinity, -infinity }) {
		text.Update(invalid);
		if (text.m_Entries.size() != 1 || text.m_Entries[0].Remaining != 0.5f) { return 4; }
	}
	text.Update(0.5f);
	assert(text.m_Entries.empty());
}
