#include "FontLoader.h"

#include <limits>
#include <map>
#include <windows.h>

#include "d3dx12.h"

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/30_Asset/Texture/CpuTextureWrite.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	// アトラス解像度(shelf packingで右→下へ詰める).
	constexpr UINT ATLAS_W = 512;
	constexpr UINT ATLAS_H = 512;
	constexpr UINT GLYPH_PAD = 2;
	constexpr UINT MAX_ATLAS_PAGES = 4; // アトラスページ上限(512x512x4=1MB/フォント).
	constexpr float GRAY_LEVELS = 64.0f; // GGO_GRAY8_BITMAPの濃淡値(1..64).

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/04.
	* @brief     : 選択したフォントを戻してGDI資源を解放する.
	**********************************************************************************/
	class FontSelectionGuard final
	{
	public:
		FontSelectionGuard(HDC Dc, HFONT Font, HGDIOBJ Previous) noexcept
			: m_Dc { Dc }, m_Font { Font }, m_Previous { Previous } {}
		~FontSelectionGuard() { SelectObject(m_Dc, m_Previous); DeleteObject(m_Font); DeleteDC(m_Dc); }
		FontSelectionGuard(const FontSelectionGuard&) = delete;
		FontSelectionGuard& operator=(const FontSelectionGuard&) = delete;
	private:
		HDC     m_Dc;       // 描画先.
		HFONT   m_Font;     // 使用中のフォント.
		HGDIOBJ m_Previous; // 元のフォント.
	};

	// アトラスページ1枚を生成する.
	MyComPtr<ID3D12Resource> CreateAtlasPage(DirectX12* pDx12)
	{
		D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Tex2D(
			DXGI_FORMAT_R8G8B8A8_UNORM, ATLAS_W, ATLAS_H, 1, 1);
		// グリフをCPUから書き足せるようにCOMMONで作る.
		// 描画時は読み取り状態へ暗黙に移り、実行が終わるとCOMMONに戻る.
		D3D12_HEAP_PROPERTIES heap = CD3DX12_HEAP_PROPERTIES(
			D3D12_CPU_PAGE_PROPERTY_WRITE_BACK, D3D12_MEMORY_POOL_L0);
		MyComPtr<ID3D12Resource> page{};
		MyAssert::IsFailed(
			_T("フォントアトラステクスチャの作成"),
			&ID3D12Device::CreateCommittedResource, pDx12->GetDevice(),
			&heap, D3D12_HEAP_FLAG_NONE, &desc,
			D3D12_RESOURCE_STATE_COMMON, nullptr,
			IID_PPV_ARGS(page.ReleaseAndGetAddressOf()));
		return page;
	}

	/**********************************************************
	* @brief     : 描画済みフレームの参照が終わってからグリフを書き込む.
	* @param[in] : Dx12   描画基盤.
	* @param[out]: Page   書き込み先のアトラス.
	* @param[in] : Region グリフの配置範囲.
	* @param[in] : Pixels グリフのRGBA画素.
	* @return    : bool 書き込めたか.
	**********************************************************/
	bool WriteAtlasGlyph(DirectX12& Dx12, ID3D12Resource& Page, const D3D12_BOX& Region,
		const std::vector<UINT32>& Pixels)
	{
		// 直前の描画が完了済みなら、続けて書き込むグリフでは待たない.
		Dx12.WaitForSubmittedGraphics();
		const UINT row_pitch = (Region.right - Region.left) * static_cast<UINT>(sizeof(UINT32));
		const UINT slice_pitch = static_cast<UINT>(Pixels.size() * sizeof(UINT32));
		return SUCCEEDED(WriteCpuTexture2D(&Page, Pixels.data(), row_pitch, slice_pitch, &Region));
	}

	std::map<int, FontLoader::FontCache>& Caches()
	{
		static std::map<int, FontLoader::FontCache> caches;
		return caches;
	}

	int g_NextId = 1;
	int g_DefaultFontId = -1;
}

// フォントを読み込み、フォントIDを返す.
int FontLoader::LoadFont(const std::wstring& FontName, int PixelHeight)
{
	if (PixelHeight == (std::numeric_limits<int>::min)()) { return -1; }

	const int id = CreateCache(FontName, PixelHeight);
	if (id >= 0) { return id; }

	// 要求フォントが使えない場合は既定フォントへフォールバックする.
	return CreateCache(L"Meiryo", PixelHeight);
}

// 既定フォントのIDを返す.
int FontLoader::GetDefaultFont()
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12 || !p_dx12->GetDevice()) { return -1; }

	if (g_DefaultFontId < 0)
	{
		g_DefaultFontId = LoadFont(L"Meiryo", 32);
	}
	return g_DefaultFontId;
}

// 描画完了後にフォントのキャッシュを解放する.
void FontLoader::Clear()
{
	Caches().clear();
	g_DefaultFontId = -1;
}

FontLoader::FontCache* FontLoader::FindCache(int FontId)
{
	const auto it = Caches().find(FontId);
	return (it != Caches().end()) ? &it->second : nullptr;
}

// フォントキャッシュとアトラスを生成する.
int FontLoader::CreateCache(const std::wstring& FaceName, int PixelHeight)
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12 || !p_dx12->GetDevice()) { return -1; }

	HDC dc = CreateCompatibleDC(nullptr);
	if (!dc) { return -1; }

	HFONT font = CreateFontW(
		-PixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
		DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
		CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, FaceName.c_str());
	if (!font) { DeleteDC(dc); return -1; }

	HGDIOBJ old_font = SelectObject(dc, font);
	if (!old_font || old_font == HGDI_ERROR) { DeleteObject(font); DeleteDC(dc); return -1; }
	FontSelectionGuard font_guard{ dc, font, old_font };

	// 動作確認を兼ねて「M」がラスタライズできるかでフォントの有効性を判定する.
	GLYPHMETRICS probe{};
	MAT2 mat = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } }; // 単位行列(16.16固定小数).
	const UINT probe_size = GetGlyphOutlineW(dc, L'M', GGO_GRAY8_BITMAP, &probe, 0, nullptr, &mat);
	if (probe_size == GDI_ERROR || probe_size == 0)
	{
		return -1;
	}

	TEXTMETRICW tm{};
	GetTextMetricsW(dc, &tm);

	FontCache cache{};
	cache.FaceName    = FaceName;
	cache.LineHeight  = static_cast<float>(tm.tmHeight);
	cache.Ascent      = static_cast<float>(tm.tmAscent);
	cache.PixelHeight = PixelHeight;

	// 文字の書き込み先を作成する.
	cache.AtlasPages.push_back(CreateAtlasPage(p_dx12));

	const int new_id = g_NextId++;
	Caches()[new_id] = std::move(cache);


	return new_id;
}

// 指定文字のグリフを取得する(未展開ならラスタライズしてアトラスへ書き込む).
const FontLoader::Glyph* FontLoader::GetGlyph(int FontId, wchar_t Char)
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	FontCache* p_cache = FindCache(FontId);
	if (!p_cache || p_cache->AtlasPages.empty()) { return nullptr; }

	const auto found = p_cache->Glyphs.find(Char);
	if (found != p_cache->Glyphs.end()) {
		++p_cache->Stats.CacheHits;
		return &found->second;
	}

	if (!p_dx12 || !p_dx12->GetDevice()) { return nullptr; }

	// フォントのグリフ情報を取得する.
	HDC dc = CreateCompatibleDC(nullptr);
	if (!dc) { return nullptr; }

	HFONT font = CreateFontW(
		-p_cache->PixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
		DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
		CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
		p_cache->FaceName.c_str()); // キャッシュ生成時と同じフェイスでラスタライズする.
	if (!font) {
		DeleteDC(dc);
		return nullptr;
	}
	HGDIOBJ old_font = SelectObject(dc, font);
	if (!old_font || old_font == HGDI_ERROR) { DeleteObject(font); DeleteDC(dc); return nullptr; }
	FontSelectionGuard font_guard{ dc, font, old_font };

	MAT2 mat = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
	GLYPHMETRICS gm{};
	UINT size = GetGlyphOutlineW(dc, Char, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &mat);

	Glyph glyph{};
	glyph.AdvanceX = static_cast<float>(gm.gmCellIncX);
	glyph.OffsetY  = static_cast<float>(p_cache->Ascent - gm.gmptGlyphOrigin.y);
	glyph.OffsetX  = static_cast<float>(gm.gmptGlyphOrigin.x);
	glyph.Width    = static_cast<float>(gm.gmBlackBoxX);
	glyph.Height   = static_cast<float>(gm.gmBlackBoxY);

	if (size != GDI_ERROR && size > 0 && gm.gmBlackBoxX > 0 && gm.gmBlackBoxY > 0)
	{
		std::vector<BYTE> buffer(size);
		if (GetGlyphOutlineW(dc, Char, GGO_GRAY8_BITMAP, &gm, size, buffer.data(), &mat) != GDI_ERROR)
		{
			// アトラス上の配置位置(shelf packing). 現ページに収まらなければ次ページ(上限まで).
			const UINT w = gm.gmBlackBoxX;
			const UINT h = gm.gmBlackBoxY;
			if (p_cache->CursorX + w + GLYPH_PAD > ATLAS_W)
			{
				p_cache->CursorX = 0;
				p_cache->CursorY += p_cache->Ascent > 0 ? static_cast<UINT>(p_cache->Ascent) : h;
				p_cache->CursorY += GLYPH_PAD;
			}
			if (p_cache->CursorY + h > ATLAS_H &&
			    p_cache->AtlasPages.size() < MAX_ATLAS_PAGES)
			{
				p_cache->AtlasPages.push_back(CreateAtlasPage(p_dx12));
				p_cache->CursorX = 0;
				p_cache->CursorY = 0;
			}

			const int page_index = static_cast<int>(p_cache->AtlasPages.size()) - 1;
			if (page_index >= 0 &&
			    p_cache->CursorY + h <= ATLAS_H && p_cache->CursorX + w <= ATLAS_W)
			{
				// GDIのグレイ(1..64)を白×アルファへ展開してアトラスへ書き込む.
				std::vector<UINT32> rgba(static_cast<size_t>(w) * h, 0);
				const UINT row_pitch = (w + 3u) & ~3u; // GDIの行はDWORD境界.
				for (UINT y = 0; y < h; ++y)
				{
					for (UINT x = 0; x < w; ++x)
					{
						const BYTE gray = buffer[y * row_pitch + x];
						if (gray == 0) { continue; } // 0=透明.
						const BYTE a = static_cast<BYTE>((gray - 1) * (255.0f / (GRAY_LEVELS - 1.0f)));
						rgba[y * w + x] = 0x00FFFFFFu | (static_cast<UINT32>(a) << 24);
					}
				}

				D3D12_BOX dst_box{ p_cache->CursorX, p_cache->CursorY, 0,
					p_cache->CursorX + w, p_cache->CursorY + h, 1 };
				ID3D12Resource& page = *p_cache->AtlasPages[static_cast<size_t>(page_index)];
				if (!WriteAtlasGlyph(*p_dx12, page, dst_box, rgba))
				{
					return nullptr;
				}

				glyph.U0 = static_cast<float>(p_cache->CursorX) / ATLAS_W;
				glyph.V0 = static_cast<float>(p_cache->CursorY) / ATLAS_H;
				glyph.U1 = static_cast<float>(p_cache->CursorX + w) / ATLAS_W;
				glyph.V1 = static_cast<float>(p_cache->CursorY + h) / ATLAS_H;
				glyph.AtlasIndex = page_index;

				p_cache->CursorX += w + GLYPH_PAD;
				++p_cache->Stats.Rasterized;
			}
			else
			{
				++p_cache->Stats.Missing; // アトラス満杯.
			}
		}
		else
		{
			++p_cache->Stats.Missing; // 欠字(GDIエラー).
		}
	}
	else
	{
		++p_cache->Stats.Missing;
	}


	return &p_cache->Glyphs.try_emplace(Char, glyph).first->second;
}

// 行の高さを返す.
float FontLoader::GetLineHeight(int FontId)
{
	FontCache* p_cache = FindCache(FontId);
	return p_cache ? p_cache->LineHeight : 0.0f;
}

// アトラスの先頭ページを返す.
ID3D12Resource* FontLoader::GetAtlas(int FontId)
{
	return GetAtlasPage(FontId, 0);
}

// 指定ページのアトラステクスチャを返す.
ID3D12Resource* FontLoader::GetAtlasPage(int FontId, int PageIndex)
{
	FontCache* p_cache = FindCache(FontId);
	if (!p_cache || PageIndex < 0 || PageIndex >= static_cast<int>(p_cache->AtlasPages.size())) { return nullptr; }
	return p_cache->AtlasPages[static_cast<size_t>(PageIndex)].Get();
}

// DEBUG用統計を返す.
FontLoader::DebugStats FontLoader::GetDebugStats(int FontId)
{
	FontCache* p_cache = FindCache(FontId);
	DebugStats stats{};
	if (p_cache)
	{
		stats = p_cache->Stats;
		stats.AtlasPages = static_cast<int>(p_cache->AtlasPages.size());
	}
	return stats;
}
