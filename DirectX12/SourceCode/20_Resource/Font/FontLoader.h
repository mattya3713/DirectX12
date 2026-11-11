#pragma once

#include <d3d12.h>
#include <string>
#include <unordered_map>
#include <vector>

#include "99_Utility/ComPtr/ComPtr.h"
#include "..\\..\\..\\Data\\Library\\DirectXTex\\Common\\d3dx12.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : フォントのグリフ生成とアトラスを管理する.
**********************************************************************************/

class FontLoader final
{
public:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : グリフのアトラス座標と描画位置.
	**********************************************************************************/
	struct Glyph
	{
		float U0 = 0.0f; float V0 = 0.0f;
		float U1 = 0.0f; float V1 = 0.0f;
		int   AtlasIndex = -1;             // 所属アトラスページ(-1=描画不可).
		float Width    = 0.0f; // ビットマップの幅.
		float Height   = 0.0f; // ビットマップの高さ.
		float OffsetX  = 0.0f; // 描画原点からグリフ左までのオフセット.
		float OffsetY  = 0.0f; // 描画原点(ベースライン)からグリフ上までのオフセット.
		float AdvanceX = 0.0f; // 次の文字への送り幅.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : グリフキャッシュの統計.
	**********************************************************************************/
	struct DebugStats
	{
		int CacheHits    = 0; // 既存グリフの再参照回数.
		int Rasterized   = 0; // 新規ラスタライズ回数.
		int Missing      = 0; // 欠字(GDIエラー・アトラス満杯)回数.
		int AtlasPages   = 0; // アトラスページ数.
	};

	/**********************************************************
	* @brief     : フォントを読み込む.
	* @param[in] : FontName    フォント名.
	* @param[in] : PixelHeight 文字の高さ(ピクセル).
	* @return    : int         フォントID. 失敗時は-1.
	**********************************************************/
	static int LoadFont(const std::wstring& FontName, int PixelHeight);

	// 既定フォント(Meiryo)のIDを返す(未ロードならロードする. 失敗時は-1).
	static int GetDefaultFont();

	// 描画完了後にキャッシュを解放する. グリフ参照とフォントIDは無効になる.
	static void Clear();

	/**********************************************************
	* @brief     : 指定文字のグリフを取得する.
	* @param[in] : FontId フォントID.
	* @param[in] : Char   取得する文字.
	* @return    : const Glyph* グリフ. 取得できない場合はnullptr.
	**********************************************************/
	static const Glyph* GetGlyph(int FontId, wchar_t Char);

	// アトラステクスチャ(TextRendererがこれをサンプリングする).
	static ID3D12Resource* GetAtlas(int FontId);

	/**********************************************************
	* @brief     : 指定ページのアトラステクスチャを取得する.
	* @param[in] : FontId    フォントID.
	* @param[in] : PageIndex ページ番号.
	* @return    : ID3D12Resource* テクスチャ. 無効な場合はnullptr.
	**********************************************************/
	static ID3D12Resource* GetAtlasPage(int FontId, int PageIndex);

	// DEBUG用統計の取得.
	static DebugStats GetDebugStats(int FontId);

	// 行の高さ(ピクセル. 改行送りに使用).
	static float GetLineHeight(int FontId);

public:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : 1フォント分のグリフとアトラス.
	**********************************************************************************/
	struct FontCache
	{
		std::vector<MyComPtr<ID3D12Resource>> AtlasPages; // CPU書き込み可能なアトラス(満杯で追加).
		std::wstring                   FaceName;              // ラスタライズに使うフェイス名.
		std::unordered_map<wchar_t, Glyph> Glyphs; // 文字コードごとのグリフ.
		float                          LineHeight  = 0.0f;
		float                          Ascent      = 0.0f;
		int                            PixelHeight = 0;       // 読み込み時に要求した高さ(グリフ生成に使う).
		UINT                           CursorX     = 0;       // アトラス内の書き込み位置(shelf packing).
		UINT                           CursorY     = 0;
		DebugStats                     Stats       = {};
	};

private:
	static FontCache* FindCache(int FontId);
	static int CreateCache(const std::wstring& FaceName, int PixelHeight);
};
