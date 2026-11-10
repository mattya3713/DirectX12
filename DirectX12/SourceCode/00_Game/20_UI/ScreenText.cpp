#include "00_Game/20_UI/ScreenText.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "10_Ggraphic/20_Render/Sprite/TextRenderer.h"
#include "20_Resource/Font/FontLoader.h"

namespace {
	// スタック表示時の行間(ピクセル).
	constexpr float STACK_LINE_GAP = 4.0f;
}

// 表示データの初期化.
ScreenText::Entry::Entry()
	: Text            {}
	, PosX            { 0.0f }
	, PosY            { 0.0f }
	, Scale           { 1.0f }
	, BaseColor       { 1.0f, 1.0f, 1.0f, 1.0f }
	, Duration        { 1.0f }
	, Remaining       { 1.0f }
	, WorldPosition   {}
	, IsWorldPosition { false }
	, StackWorld      { false }
	, WorldSlot       { 0 }
{
}

// 初期化.
ScreenText::ScreenText()
	: m_Entries {}
{
}

// 画面上にテキストを表示.
void ScreenText::Show(const std::string& Text,
	float PosX, float PosY,
	float Duration,
	float Scale,
	const DirectX::XMFLOAT4& Color)
{
	if (!CanShow(Text, Duration)) { return; }

	Entry entry{};
	entry.Text      = Text;
	entry.PosX      = PosX;
	entry.PosY      = PosY;
	entry.Scale     = Scale;
	entry.BaseColor = Color;
	entry.Duration  = Duration;
	entry.Remaining = Duration;
	m_Entries.push_back(std::move(entry));
}

// ワールド座標にテキストを表示.
void ScreenText::ShowWorld(const std::string& Text,
	const DirectX::XMFLOAT3& WorldPosition,
	float Duration,
	float Scale,
	const DirectX::XMFLOAT4& Color,
	bool Stack)
{
	if (!CanShow(Text, Duration)) { return; }

	Entry entry{};
	entry.Text            = Text;
	entry.Scale           = Scale;
	entry.BaseColor       = Color;
	entry.Duration        = Duration;
	entry.Remaining       = Duration;
	entry.WorldPosition   = WorldPosition;
	entry.IsWorldPosition = true;
	entry.StackWorld      = Stack;

	if (Stack) {
		// 表示中のスタックと重ならない最小スロットを使う(寿命が切れたものは自然に空く).
		for (std::size_t slot = 0; slot <= m_Entries.size(); ++slot) {
			bool is_used = false;
			for (const Entry& e : m_Entries) {
				if (e.IsWorldPosition && e.StackWorld && e.WorldSlot == slot) {
					is_used = true;
					break;
				}
			}
			if (!is_used) {
				entry.WorldSlot = slot;
				break;
			}
		}
	}

	m_Entries.push_back(std::move(entry));
}

// 表示時間の更新.
void ScreenText::Update(float DeltaTime)
{
	if (!std::isfinite(DeltaTime)) { return; }

	for (Entry& e : m_Entries) {
		e.Remaining -= DeltaTime;
	}

	// 期限切れを末尾へ集めて一括削除する.
	m_Entries.erase(
		std::remove_if(m_Entries.begin(), m_Entries.end(),
			[](const Entry& e) { return e.Remaining <= 0.0f; }),
		m_Entries.end());
}

// 画面固定テキストの描画.
void ScreenText::Draw(TextRenderer& Renderer) const
{
	const int font_id = FontLoader::GetDefaultFont();

	for (const Entry& e : m_Entries) {
		// 投影行列が無いため、ワールド座標のエントリは描画しない.
		if (e.IsWorldPosition) { continue; }

		const DirectX::XMFLOAT4 color{ e.BaseColor.x, e.BaseColor.y, e.BaseColor.z, CalculateAlpha(e) };
		Renderer.DrawText2D(font_id, e.Text, e.PosX, e.PosY, e.Scale, color);
	}
}

// テキストの描画.
void ScreenText::Draw(TextRenderer& Renderer,
	const DirectX::XMMATRIX& ViewProjection,
	float CanvasWidth, float CanvasHeight) const
{
	const int font_id = FontLoader::GetDefaultFont();

	for (const Entry& e : m_Entries) {
		float pos_x = e.PosX;
		float pos_y = e.PosY;

		if (e.IsWorldPosition) {
			// 保持したワールド座標を毎回投影し直す(カメラ移動に追従させる).
			if (!TryProjectWorldPosition(e.WorldPosition, ViewProjection, CanvasWidth, CanvasHeight, pos_x, pos_y)) { continue; }

			if (e.StackWorld) {
				// 同じ接触点の数字が重ならないよう、スロット分だけ上へずらす.
				const float line_spacing = FontLoader::GetLineHeight(font_id) * e.Scale + STACK_LINE_GAP;
				const float slot_offset  = static_cast<float>(e.WorldSlot) * line_spacing;
				pos_y -= slot_offset;
				if (!std::isfinite(line_spacing) || !std::isfinite(pos_x) || !std::isfinite(pos_y)) { continue; }
			}
		}

		const DirectX::XMFLOAT4 color{ e.BaseColor.x, e.BaseColor.y, e.BaseColor.z, CalculateAlpha(e) };
		Renderer.DrawText2D(font_id, e.Text, pos_x, pos_y, e.Scale, color);
	}
}

// 表示を消去.
void ScreenText::Clear() noexcept
{
	m_Entries.clear();
}

// ワールド座標を画面座標へ投影.
bool ScreenText::TryProjectWorldPosition(const DirectX::XMFLOAT3& WorldPosition,
	const DirectX::XMMATRIX& ViewProjection,
	float CanvasWidth, float CanvasHeight,
	float& OutX, float& OutY) noexcept
{
	if (!std::isfinite(CanvasWidth) || !std::isfinite(CanvasHeight) ||
		CanvasWidth <= 0.0f || CanvasHeight <= 0.0f) {
		return false;
	}
	if (!std::isfinite(WorldPosition.x) || !std::isfinite(WorldPosition.y) || !std::isfinite(WorldPosition.z)) {
		return false;
	}

	constexpr float MIN_CLIP_W = 1.0e-5f;

	const DirectX::XMVECTOR clip = DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&WorldPosition), ViewProjection);
	DirectX::XMFLOAT4 clip_values{};
	DirectX::XMStoreFloat4(&clip_values, clip);

	if (!std::isfinite(clip_values.x) || !std::isfinite(clip_values.y) ||
		!std::isfinite(clip_values.z) || !std::isfinite(clip_values.w) ||
		clip_values.w <= MIN_CLIP_W) {
		return false;
	}

	const float ndc_x = clip_values.x / clip_values.w;
	const float ndc_y = clip_values.y / clip_values.w;
	const float ndc_z = clip_values.z / clip_values.w;

	// 奥行き・画面範囲の外は描画しない(端へ張り付けない).
	if (!std::isfinite(ndc_x) || !std::isfinite(ndc_y) || !std::isfinite(ndc_z) ||
		ndc_z < 0.0f || ndc_z > 1.0f ||
		ndc_x < -1.0f || ndc_x > 1.0f ||
		ndc_y < -1.0f || ndc_y > 1.0f) {
		return false;
	}

	OutX = (0.5f * ndc_x + 0.5f) * CanvasWidth;
	OutY = (0.5f - 0.5f * ndc_y) * CanvasHeight;
	return true;
}

// 表示色のアルファを計算.
float ScreenText::CalculateAlpha(const Entry& Item) noexcept
{
	float alpha = Item.BaseColor.w;

	// 残り時間が閾値を下回ったら線形フェードアウトする.
	const float fade_start = Item.Duration * FADE_START_RATIO;
	if (Item.Remaining < fade_start && fade_start > 0.0f) {
		alpha *= (Item.Remaining / fade_start);
	}
	return alpha;
}

// 文字列と表示時間が有効か確認.
bool ScreenText::CanShow(const std::string& Text, float Duration) noexcept
{
	return !Text.empty() && std::isfinite(Duration) && Duration > 0.0f;
}
