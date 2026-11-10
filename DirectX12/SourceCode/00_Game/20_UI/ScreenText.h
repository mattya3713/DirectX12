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

	/**********************************************************
	* @brief     : 画面固定位置にテキストを表示.
	* @param[in] : Text     表示文字列.
	* @param[in] : PosX     X座標(ピクセル).
	* @param[in] : PosY     Y座標(ピクセル).
	* @param[in] : Duration 表示時間(秒).
	* @param[in] : Scale    表示倍率.
	* @param[in] : Color    表示色.
	**********************************************************/
	void Show(const std::string& Text,
		float PosX, float PosY,
		float Duration,
		float Scale = 1.0f,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	/**********************************************************
	* @brief     : ワールド座標の位置にテキストを表示.
	* @param[in] : Text          表示文字列.
	* @param[in] : WorldPosition 表示位置.
	* @param[in] : Duration      表示時間(秒).
	* @param[in] : Scale         表示倍率.
	* @param[in] : Color         表示色.
	* @param[in] : Stack         表示中の文字を行ごとに分けるか.
	**********************************************************/
	void ShowWorld(const std::string& Text,
		const DirectX::XMFLOAT3& WorldPosition,
		float Duration,
		float Scale = 1.0f,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f },
		bool Stack = false);

	void Update(float DeltaTime);

	// 画面固定座標のみ描画する(ワールド座標のエントリは投影行列が無いため描画しない).
	void Draw(TextRenderer& Renderer) const;

	/**********************************************************
	* @brief         : 画面座標とワールド座標のテキストを描画.
	* @param[in,out] : Renderer       テキスト描画先.
	* @param[in]     : ViewProjection ビュー・プロジェクション行列.
	* @param[in]     : CanvasWidth    描画先の幅(ピクセル).
	* @param[in]     : CanvasHeight   描画先の高さ(ピクセル).
	**********************************************************/
	void Draw(TextRenderer& Renderer,
		const DirectX::XMMATRIX& ViewProjection,
		float CanvasWidth, float CanvasHeight) const;

	void Clear() noexcept;

	/**********************************************************
	* @brief      : ワールド座標を画面座標へ投影.
	* @param[in]  : WorldPosition  投影する位置.
	* @param[in]  : ViewProjection ビュー・プロジェクション行列.
	* @param[in]  : CanvasWidth    描画先の幅(ピクセル).
	* @param[in]  : CanvasHeight   描画先の高さ(ピクセル).
	* @param[out] : OutX           X座標の出力先.
	* @param[out] : OutY           Y座標の出力先.
	* @return     : bool 画面内に投影できた場合はtrue.
	**********************************************************/
	static bool TryProjectWorldPosition(const DirectX::XMFLOAT3& WorldPosition,
		const DirectX::XMMATRIX& ViewProjection,
		float CanvasWidth, float CanvasHeight,
		float& OutX, float& OutY) noexcept;

private:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/27.
	* @brief     : 表示中のテキスト情報.
	**********************************************************************************/
	struct Entry final
	{
		Entry();

		std::string Text; // 表示文字列.
		float PosX;       // 画面X座標.
		float PosY;       // 画面Y座標.
		float Scale;      // 表示倍率.
		DirectX::XMFLOAT4 BaseColor;       // 表示色.
		float Duration;  // 表示時間(秒).
		float Remaining; // 残り時間(秒).
		DirectX::XMFLOAT3 WorldPosition;   // ワールド座標.
		bool IsWorldPosition; // ワールド座標を使うか.
		bool StackWorld;      // 表示位置を重ねずに並べるか.
		std::size_t WorldSlot; // 表示位置の番号.
	};
	// 残り時間からフェード込みのアルファを求める.
	static float CalculateAlpha(const Entry& Item) noexcept;

	/**********************************************************
	* @brief     : 文字列と表示時間が有効か確認する.
	* @param[in] : Text     表示文字列.
	* @param[in] : Duration 表示時間(秒).
	* @return    : 表示できる場合はtrue.
	**********************************************************/
	static bool CanShow(const std::string& Text, float Duration) noexcept;

	// 残り時間がこの割合を下回ったらフェードアウトを開始する.
	static constexpr float FADE_START_RATIO = 0.4f;

	std::vector<Entry> m_Entries; // 表示中のテキスト.
};
