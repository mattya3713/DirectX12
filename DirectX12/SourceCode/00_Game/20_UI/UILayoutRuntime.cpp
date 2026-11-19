#include "UILayoutRuntime.h"

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/20_Render/Sprite/SpriteRenderer.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	// テクスチャ未指定時に使うフォールバック画像(既存アセットを流用).
	constexpr const char* FALLBACK_IMAGE_PATH = "Data\\Image\\toon01.bmp";
}

// 描画する(レイヤー昇順. 解像度は実値から毎フレーム計算してアンカー位置が破綻しないようにする).
void UILayoutRuntime::Draw(SpriteRenderer& Renderer, float EntranceProgress)
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12) { return; }

	const float screen_w = static_cast<float>(p_dx12->GetBackBufferWidth());
	const float screen_h = static_cast<float>(p_dx12->GetBackBufferHeight());

	// テクスチャ解決結果を要素ごとにキャッシュ(同じImageIdの再解決を避ける).
	// GetTextureByPathが返す参照はここで受け取り、スコープ終了時に解放する.
	std::map<std::string, MyComPtr<ID3D12Resource>> resolved;

	for (const std::string& id : m_Model.GetSortedIdsByLayer())
	{
		const UIElementDesc* p_element = m_Model.Find(id);
		if (!p_element || !p_element->IsVisible || p_element->Type != "Sprite") { continue; }

		auto texture_it = resolved.find(p_element->ImageId);
		if (texture_it == resolved.end())
		{
			const std::string path = p_element->ImageId.empty() ? FALLBACK_IMAGE_PATH : p_element->ImageId;
			MyComPtr<ID3D12Resource> texture = p_dx12->GetTextureByPath(path.c_str());
			texture_it = resolved.emplace(p_element->ImageId, std::move(texture)).first;
		}

		ID3D12Resource* p_texture = texture_it->second.Get();
		if (!p_texture) { continue; } // 画像欠損時はその要素だけ描画をスキップする.

		float pos_x = 0.0f, pos_y = 0.0f;
		const bool is_legacy_image = p_element->ImageId.rfind("Data/Image/LegacyHUD/", 0) == 0 ||
			p_element->ImageId.rfind("Data\\Image\\LegacyHUD\\", 0) == 0;
		const float draw_scale = is_legacy_image ? (std::min)(screen_w / 1280.0f, screen_h / 720.0f) : 1.0f;
		if (is_legacy_image && (!std::isfinite(draw_scale) || draw_scale <= 0.0f)) { continue; }
		UILayoutModel::GetPosition(*p_element, is_legacy_image ? 1280.0f : screen_w,
			is_legacy_image ? 720.0f : screen_h, pos_x, pos_y);
		if (is_legacy_image) {
			pos_x = (screen_w - 1280.0f * draw_scale) * 0.5f + pos_x * draw_scale;
			pos_y = (screen_h - 720.0f * draw_scale) * 0.5f + pos_y * draw_scale;
		}
		const float entrance = std::clamp(EntranceProgress, 0.0f, 1.0f);
		const float fit = (std::min)(screen_w / 1280.0f, screen_h / 720.0f);
		if (p_element->Name.rfind("BossHP", 0) == 0) { pos_y -= 70.0f * fit * (1.0f - entrance); }
		else if (p_element->Name.rfind("Player", 0) == 0) { pos_x -= 480.0f * fit * (1.0f - entrance); }
		const HealthTrail* p_trail = nullptr;
		if (p_element->Name == "PlayerHP") { p_trail = &m_PlayerHealthTrail; }
		else if (p_element->Name == "BossHP") { p_trail = &m_BossHealthTrail; }
		if (p_trail && p_trail->Initialized) {
			const auto base_it = m_BaseWidths.find(p_element->Id);
			const float base_width = (base_it != m_BaseWidths.end()) ? base_it->second : p_element->Width;
			const float trail_width = base_width * p_trail->Ratio;
			if (trail_width > p_element->Width) {
				ID3D12Resource* p_trail_texture = p_texture;
				DirectX::XMFLOAT4 trail_color{ 0.65f, 0.0f, 0.0f, p_element->ColorA };
				const bool is_display_gauge = p_element->ImageId == "Data/Image/LegacyHUD/Display/HPGauge.png" ||
					p_element->ImageId == "Data\\Image\\LegacyHUD\\Display\\HPGauge.png";
				if (is_legacy_image && (is_display_gauge || p_element->ImageId == "Data/Image/LegacyHUD/HPGauge.png" ||
					p_element->ImageId == "Data\\Image\\LegacyHUD\\HPGauge.png")) {
					const std::string damage_path = is_display_gauge ? "Data/Image/LegacyHUD/Display/HPDamage.png" :
						"Data/Image/LegacyHUD/HPDamage.png";
					auto damage_it = resolved.find(damage_path);
					if (damage_it == resolved.end()) {
						MyComPtr<ID3D12Resource> damage_texture = p_dx12->GetTextureByPath(damage_path.c_str());
						damage_it = resolved.emplace(damage_path, std::move(damage_texture)).first;
					}
					p_trail_texture = damage_it->second.Get();
					trail_color = { 1.0f, 1.0f, 1.0f, 1.0f };
				}
				if (p_trail_texture) {
					Renderer.DrawSprite2D(p_trail_texture, pos_x + p_element->Width * draw_scale, pos_y,
						(trail_width - p_element->Width) * draw_scale, p_element->Height * draw_scale, trail_color);
				}
			}
		}
		Renderer.DrawSprite2D(p_texture, pos_x, pos_y,
			p_element->Width * draw_scale, p_element->Height * draw_scale,
			is_legacy_image ? DirectX::XMFLOAT4{ 1.0f, 1.0f, 1.0f, 1.0f } :
				DirectX::XMFLOAT4{ p_element->ColorR, p_element->ColorG, p_element->ColorB, p_element->ColorA });
	}
}
