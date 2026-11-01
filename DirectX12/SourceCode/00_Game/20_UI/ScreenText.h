#pragma once

#include <DirectXMath.h>
#include <cstddef>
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

	// 命中点は値で保持し、カメラ移動後も投影し直す.
	// Stack=trueでは連続ヒットの数値を行で分ける.
	void ShowWorld(const std::string& Text,
		const DirectX::XMFLOAT3& WorldPosition,
		float Duration,
		float Scale = 1.0f,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f },
		bool Stack = false);

	void Update(float DeltaTime);

	// 画面固定座標のみ描画する(ワールド座標のエントリは投影行列が無いため描画しない).
	void Draw(TextRenderer& Renderer) const;

	// 画面固定座標とワールド座標の両方を描画する.
	// ViewProjection: 現在パスのview*proj(行ベクトル前提). CanvasWidth/Height: 描画先のピクセルサイズ.
	void Draw(TextRenderer& Renderer,
		const DirectX::XMMATRIX& ViewProjection,
		float CanvasWidth, float CanvasHeight) const;

	void Clear() noexcept;

	// ワールド座標を画面ピクセル座標へ投影する. 画面外・NDC範囲外・非有限値はfalseを返す.
	static bool TryProjectWorldPosition(const DirectX::XMFLOAT3& WorldPosition,
		const DirectX::XMMATRIX& ViewProjection,
		float CanvasWidth, float CanvasHeight,
		float& OutX, float& OutY) noexcept;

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
		DirectX::XMFLOAT3  WorldPosition = {};    // 表示開始時のワールド座標(コピー).
		bool               IsWorldPosition = false;
		bool               StackWorld      = false; // 重なり順のスロットを使うか.
		std::size_t        WorldSlot       = 0;     // 表示中のスタック内での重なり順.
	};

	// 残り時間からフェード込みのアルファを求める.
	static float CalculateAlpha(const Entry& Item) noexcept;

	// 残り時間がこの割合を下回ったらフェードアウトを開始する.
	static constexpr float kFadeStartRatio = 0.4f;

	std::vector<Entry> m_Entries;
};
