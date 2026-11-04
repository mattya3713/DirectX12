#pragma once

#include <DirectXMath.h>
#include <string>

class SpriteRenderer;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : フォントの文字を画面に描画する.
**********************************************************************************/

class TextRenderer final
{
public:
	explicit TextRenderer(SpriteRenderer& Sprites);
	TextRenderer(const TextRenderer&) = delete;
	TextRenderer& operator=(const TextRenderer&) = delete;

	/**********************************************************
	* @brief     : 選択中のフォントで文字列を描画する.
	* @param[in] : Utf8Text UTF-8文字列.
	* @param[in] : PosX     横位置.
	* @param[in] : PosY     縦位置.
	* @param[in] : Scale    拡大率.
	* @param[in] : Color    文字色.
	**********************************************************/
	void DrawText2D(const std::string& Utf8Text,
		float PosX, float PosY, float Scale,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	/**********************************************************
	* @brief     : 指定フォントで文字列を描画する.
	* @param[in] : FontId   フォントID.
	* @param[in] : Utf8Text UTF-8文字列.
	* @param[in] : PosX     横位置.
	* @param[in] : PosY     縦位置.
	* @param[in] : Scale    拡大率.
	* @param[in] : Color    文字色.
	**********************************************************/
	void DrawText2D(int FontId, const std::string& Utf8Text,
		float PosX, float PosY, float Scale,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	/**********************************************************
	* @brief     : キーから文字列を取得して描画する.
	* @param[in] : FontId フォントID.
	* @param[in] : Key    ローカライズキー.
	* @param[in] : PosX   横位置.
	* @param[in] : PosY   縦位置.
	* @param[in] : Scale  拡大率.
	* @param[in] : Color  文字色.
	**********************************************************/
	void DrawTextLocalized(int FontId, const std::string& Key,
		float PosX, float PosY, float Scale,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	// フォントIDの設定.
	static int  GetActiveFontId() noexcept { return s_ActiveFontId; }
	static void SetActiveFont(int FontId) noexcept { s_ActiveFontId = FontId; }

private:
	SpriteRenderer& m_Sprites; // 文字描画先.
	static inline int s_ActiveFontId = -1; // -1=FontLoader既定.
};
