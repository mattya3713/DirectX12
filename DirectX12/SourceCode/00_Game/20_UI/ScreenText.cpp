#include "00_Game/20_UI/ScreenText.h"

#include <algorithm>

#include "10_Ggraphic/20_Render/Sprite/TextRenderer.h"
#include "20_Resource/Font/FontLoader.h"

void ScreenText::Show(const std::string& Text,
	float PosX, float PosY,
	float Duration,
	float Scale,
	const DirectX::XMFLOAT4& Color)
{
	if (Text.empty() || Duration <= 0.0f) { return; }

	Entry entry;
	entry.Text      = Text;
	entry.PosX      = PosX;
	entry.PosY      = PosY;
	entry.Scale     = Scale;
	entry.BaseColor = Color;
	entry.Duration  = Duration;
	entry.Remaining = Duration;
	m_Entries.push_back(std::move(entry));
}

void ScreenText::Update(float DeltaTime)
{
	for (Entry& e : m_Entries) {
		e.Remaining -= DeltaTime;
	}

	// 期限切れを末尾へ集めて一括削除する.
	m_Entries.erase(
		std::remove_if(m_Entries.begin(), m_Entries.end(),
			[](const Entry& e) { return e.Remaining <= 0.0f; }),
		m_Entries.end());
}

void ScreenText::Draw(TextRenderer& Renderer) const
{
	const int font_id = FontLoader::GetDefaultFont();

	for (const Entry& e : m_Entries) {
		float alpha = e.BaseColor.w;

		// 残り時間が閾値を下回ったら線形フェードアウトする.
		const float fade_start = e.Duration * kFadeStartRatio;
		if (e.Remaining < fade_start && fade_start > 0.0f) {
			alpha *= (e.Remaining / fade_start);
		}

		const DirectX::XMFLOAT4 color{ e.BaseColor.x, e.BaseColor.y, e.BaseColor.z, alpha };
		Renderer.DrawText2D(font_id, e.Text, e.PosX, e.PosY, e.Scale, color);
	}
}

void ScreenText::Clear() noexcept
{
	m_Entries.clear();
}