#pragma once

#include <cstddef>
#include <string>
#include <vector>
#include <DirectXMath.h>

class TextRenderer;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/27.
* @brief     : 画面上の一時テキストを管理する.
**********************************************************************************/
class ScreenText final
{
public:
	ScreenText();

	/**
	 * @brief : 画面固定位置にテキストを表示.
	 * @param Text : 表示文字列.
	 * @param PosX : X座標(ピクセル).
	 * @param PosY : Y座標(ピクセル).
	 * @param Duration : 表示時間(秒).
	 * @param Scale : 表示倍率.
	 * @param Color : 表示色.
	 */
	void Show(const std::string& Text,
		float PosX, float PosY,
		float Duration,
		float Scale = 1.0f,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	/**
	 * @brief : ワールド座標の位置にテキストを表示.
	 * @param Text : 表示文字列.
	 * @param WorldPosition : 表示位置.
	 * @param Duration : 表示時間(秒).
	 * @param Scale : 表示倍率.
	 * @param Color : 表示色.
	 * @param Stack : 表示中の文字を行ごとに分けるか.
	 */
	void ShowWorld(const std::string& Text,
		const DirectX::XMFLOAT3& WorldPosition,
		float Duration,
		float Scale = 1.0f,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f },
		bool Stack = false);

	void Update(float DeltaTime);

	// 画面固定座標のみ描画する(ワールド座標のエントリは投影行列が無いため描画しない).
	void Draw(TextRenderer& Renderer) const;

	/**
	 * @brief : 画面座標とワールド座標のテキストを描画.
	 * @param Renderer : テキスト描画先.
	 * @param ViewProjection : ビュー・プロジェクション行列.
	 * @param CanvasWidth : 描画先の幅(ピクセル).
	 * @param CanvasHeight : 描画先の高さ(ピクセル).
	 */
	void Draw(TextRenderer& Renderer,
		const DirectX::XMMATRIX& ViewProjection,
		float CanvasWidth, float CanvasHeight) const;

	void Clear() noexcept;

	/**
	 * @brief : ワールド座標を画面座標へ投影.
	 * @param WorldPosition : 投影する位置.
	 * @param ViewProjection : ビュー・プロジェクション行列.
	 * @param CanvasWidth : 描画先の幅(ピクセル).
	 * @param CanvasHeight : 描画先の高さ(ピクセル).
	 * @param OutX : X座標の出力先.
	 * @param OutY : Y座標の出力先.
	 * @return : 画面内に投影できた場合はtrue.
	 */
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

	std::vector<Entry> m_Entries; // 表示中のテキスト.
};
