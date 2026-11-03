#pragma once

#include <DirectXMath.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 画面空間UIの位置や表示状態を保持する基底クラス.
**********************************************************************************/

class UIObject
{
public:
	UIObject() noexcept;
	virtual ~UIObject();

	UIObject(const UIObject&) = delete;
	UIObject& operator=(const UIObject&) = delete;

	virtual void Update();
	virtual void Draw();

public:
	// 画面座標の設定(ピクセル、左上原点).
	const DirectX::XMFLOAT2& GetPosition() const noexcept { return m_Position; }
	void SetPosition(const DirectX::XMFLOAT2& Position) noexcept { m_Position = Position; }

	// サイズの設定(ピクセル).
	const DirectX::XMFLOAT2& GetSize() const noexcept { return m_Size; }
	void SetSize(const DirectX::XMFLOAT2& Size) noexcept { m_Size = Size; }

	// 回転角の設定(度、中心周り).
	float GetRotationDeg() const noexcept { return m_RotationDeg; }
	void SetRotationDeg(float RotationDeg) noexcept { m_RotationDeg = RotationDeg; }

	// レイヤー深度の設定(大きいほど前面).
	int GetLayer() const noexcept { return m_Layer; }
	void SetLayer(int Layer) noexcept { m_Layer = Layer; }

	// UI色の設定(RGBA).
	const DirectX::XMFLOAT4& GetColor() const noexcept { return m_Color; }
	void SetColor(const DirectX::XMFLOAT4& Color) noexcept { m_Color = Color; }

	// 表示状態の設定.
	bool IsVisible() const noexcept { return m_IsVisible; }
	void SetVisible(bool IsVisible) noexcept { m_IsVisible = IsVisible; }

private:
	DirectX::XMFLOAT2 m_Position;    // 画面座標(ピクセル).
	DirectX::XMFLOAT2 m_Size;        // サイズ(ピクセル).
	float             m_RotationDeg; // 回転角(度).
	int               m_Layer;       // レイヤー深度.
	DirectX::XMFLOAT4 m_Color;       // UI色(RGBA).
	bool              m_IsVisible;   // 表示状態.
};
