#pragma once

#include <DirectXMath.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 平行光源とシャドウマップ用の行列を管理する.
**********************************************************************************/

class DirectionLight final
{
public:
	DirectionLight() noexcept;

	DirectionLight(const DirectionLight&) = delete;
	DirectionLight& operator=(const DirectionLight&) = delete;

	// 光の方向の設定.
	const DirectX::XMFLOAT3& GetDirection() const noexcept { return m_Direction; }
	void SetDirection(const DirectX::XMFLOAT3& Direction) noexcept;

	// ライト色の設定.
	const DirectX::XMFLOAT3& GetColor() const noexcept { return m_Color; }
	void SetColor(const DirectX::XMFLOAT3& Color) noexcept { m_Color = Color; }

	// シャドウバイアスの設定.
	float GetShadowBias() const noexcept { return m_ShadowBias; }
	void SetShadowBias(float Bias) noexcept { m_ShadowBias = Bias; }

	// 光源のビュー行列を取得.
	DirectX::XMMATRIX GetLightViewMatrix() const noexcept;
	// 光源の正射影行列を取得.
	DirectX::XMMATRIX GetLightProjMatrix() const noexcept;

#if _DEBUG
	void DrawDebugPanel();
#endif

private:
	static constexpr float SHADOW_AREA_SIZE = 30.0f; // シャドウマップの幅と高さ.
	static constexpr float LIGHT_DISTANCE   = 25.0f; // 光源視点と中心の距離.
	static constexpr float SHADOW_NEAR_Z    = 1.0f;  // ニアクリップ.
	static constexpr float SHADOW_FAR_Z     = 60.0f; // ファークリップ.

	DirectX::XMFLOAT3 m_Direction;  // 光の進行方向(正規化済み).
	DirectX::XMFLOAT3 m_Color;      // ライト色(RGB).
	float             m_ShadowBias; // 深度比較用バイアス.
};
