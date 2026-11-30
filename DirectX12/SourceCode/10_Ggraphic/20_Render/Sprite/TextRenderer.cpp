#include "TextRenderer.h"

#include <Windows.h>

#include "SpriteRenderer.h"
#include "20_Resource/Font/FontLoader.h"
#include "99_Utility/Localization/LocalizationTable.h"
#include "99_Utility/String/String.h"

#if _DEBUG
#include "20_Resource/Font/FontRegistry.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Debug/Imgui/DebugConsole.h"

// デバッグコンソールへフォント切替・情報表示コマンドを登録する(初回Draw時に1度).
static void RegisterFontDebugCommands()
{
	static bool s_registered = false;
	if (s_registered) { return; }

	DebugConsole* p_console = ServiceLocator::Get<DebugConsole>();
	if (!p_console) { return; }

	s_registered = true;

	// font <id> : アクティブフォントを切り替える(FontRegistry未登録なら既定へ戻す).
	p_console->RegisterCommand("font", [](const DebugConsole::CommandArgs& Args) {
		if (Args.size() < 2) { return; }
		const int id = FontRegistry::Resolve(Args[1]);
		TextRenderer::SetActiveFont(id);
	});

	// fontinfo : 登録フォントの状態(ID/File/Fallback/LoaderID)をログへ出力.
	p_console->RegisterCommand("fontinfo", [](const DebugConsole::CommandArgs&) {
		DebugLog* p_log = ServiceLocator::Get<DebugLog>();
		for (const auto& entry : FontRegistry::Entries())
		{
			const std::string line = "[font] " + entry.Id + " : " + entry.File +
				(entry.Fallback ? " [fallback]" : "") +
				" loader=" + std::to_string(entry.LoaderFontId);
			if (p_log) { p_log->LogInfo(line); }
			OutputDebugStringA((line + "\n").c_str());
		}
	});
}
#endif

// 初期化.
TextRenderer::TextRenderer(SpriteRenderer& Sprites)
	: m_Sprites { Sprites }
{
}

// 直接文字列(UTF-8)を画面座標へ描画する.
void TextRenderer::DrawText2D(const std::string& Utf8Text,
	float PosX, float PosY, float Scale,
	const DirectX::XMFLOAT4& Color)
{
#if _DEBUG
	RegisterFontDebugCommands();
#endif
	DrawText2D((s_ActiveFontId >= 0) ? s_ActiveFontId : FontLoader::GetDefaultFont(), Utf8Text, PosX, PosY, Scale, Color);
}

// 指定フォントで文字列を描画する.
void TextRenderer::DrawText2D(int FontId, const std::string& Utf8Text,
	float PosX, float PosY, float Scale,
	const DirectX::XMFLOAT4& Color)
{
	// UTF-8を優先してワイド文字へ変換し、非UTF-8リテラルの場合だけANSIコードページへフォールバックする.
	std::wstring wide{};
	if (!Utf8Text.empty())
	{
		const int utf8_len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
			Utf8Text.data(), static_cast<int>(Utf8Text.size()), nullptr, 0);
		if (utf8_len > 0)
		{
			wide.resize(static_cast<std::size_t>(utf8_len));
			MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
				Utf8Text.data(), static_cast<int>(Utf8Text.size()), wide.data(), utf8_len);
		}
		else
		{
			wide = MyString::StringToWString(Utf8Text);
		}
	}
	if (wide.empty()) { return; }

	const float line_height = FontLoader::GetLineHeight(FontId) * Scale;
	if (line_height <= 0.0f) { return; }

	float cursor_x = PosX;
	float cursor_y = PosY;

	for (wchar_t ch : wide)
	{
		if (ch == L'\n')
		{
			cursor_x = PosX;
			cursor_y += line_height;
			continue;
		}

		const FontLoader::Glyph* p_glyph = FontLoader::GetGlyph(FontId, ch);
		if (!p_glyph)
		{
			cursor_x += Scale; // 欠字は既定幅で送る.
			continue;
		}

		// 空白やアトラスに載らない文字も、描画の有無に関わらず送り幅を使う.
		ID3D12Resource* p_atlas{ nullptr };
		if (p_glyph->Width > 0.0f && p_glyph->AtlasIndex >= 0) {
			p_atlas = FontLoader::GetAtlasPage(FontId, p_glyph->AtlasIndex);
		}
		if (p_atlas)
		{
			m_Sprites.DrawSprite2DUV(p_atlas,
				cursor_x + p_glyph->OffsetX * Scale,
				cursor_y + p_glyph->OffsetY * Scale,
				p_glyph->Width * Scale,
				p_glyph->Height * Scale,
				p_glyph->U0, p_glyph->V0, p_glyph->U1, p_glyph->V1,
				Color);
		}

		cursor_x += (p_glyph->AdvanceX > 0.0f) ? p_glyph->AdvanceX * Scale : Scale;
	}
}

// ローカライズキー版.
void TextRenderer::DrawTextLocalized(int FontId, const std::string& Key,
	float PosX, float PosY, float Scale,
	const DirectX::XMFLOAT4& Color)
{
	DrawText2D(FontId, LocalizationTable::Instance().GetText(Key), PosX, PosY, Scale, Color);
}
