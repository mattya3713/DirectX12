#pragma once

#include <DirectXMath.h>
#include <string>
#include <vector>

class TextRenderer;

/**********************************************************************************
* @brief     : 画面空間テキストの一時表示基盤(HUD/テロップ/ポップアップ共通).
*            : Show()でエントリを積み、Update()で残り時間を消費し、Draw()で描画する.
*            : フェードは残り時間が FADE_START_RATIO 以下になった時点から線形で行う.
**********************************************************************************/
class ScreenText final
{
public:
	// 画面固定座標にテキストを表示する(ダメージ数値・ボス名等).
	// Duration: 表示秒数. Scale: TextRenderer に渡すスケール. Color: RGBAの初期色(アルファはフェードで上書き).
	void Show(const std::string& Text,
		float PosX, float PosY,
		float Duration,
		float Scale = 1.0f,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	void Update(float DeltaTime);
	void Draw(TextRenderer& Renderer) const;

	void Clear() noexcept;

private:
	struct Entry
	{
		std::string        Text;
		float              PosX        = 0.0f;
		float              PosY        = 0.0f;
		float              Scale       = 1.0f;
		DirectX::XMFLOAT4  BaseColor   = { 1.0f, 1.0f, 1.0f, 1.0f };
		float              Duration    = 1.0f;   // 表示秒数(初期値).
		float              Remaining   = 1.0f;   // 残り秒数.
	};

	// 残り時間がこの割合を下回ったらフェードアウトを開始する.
	static constexpr float kFadeStartRatio = 0.4f;

	std::vector<Entry> m_Entries;
};