#pragma once

#include <string>

#include <DirectXMath.h>

#include "00_Game/10_Object/30_UIObject/UIObject.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 画像の識別子とUV矩形を保持するUI.
**********************************************************************************/

class UISpriteObject final : public UIObject
{
public:
	UISpriteObject()
		: m_ImageId {}
		, m_UVRect  { 0.0f, 0.0f, 1.0f, 1.0f }
	{
	}
	~UISpriteObject() override = default;

public:
	// 画像アセット識別子の設定.
	const std::string& GetImageId() const noexcept { return m_ImageId; }
	void SetImageId(const std::string& ImageId) { m_ImageId = ImageId; }

	// UV矩形の設定(left, top, right, bottom).
	const DirectX::XMFLOAT4& GetUVRect() const noexcept { return m_UVRect; }
	void SetUVRect(const DirectX::XMFLOAT4& UVRect) noexcept { m_UVRect = UVRect; }

private:
	std::string       m_ImageId; // 画像アセット識別子.
	DirectX::XMFLOAT4 m_UVRect;  // UV矩形.
};
