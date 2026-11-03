#pragma once

#include <cstdint>
#include <string>

#include <DirectXMath.h>

#include "00_Game/10_Object/00_Base/GameObject.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : ワールド空間のスプライト情報を保持する基底クラス.
**********************************************************************************/

class SpriteObject : public GameObject
{
public:
	// スプライトの向き制御種別(解釈はRenderer側).
	enum class eBillboard : std::uint8_t
	{
		None = 0,      // 向き固定(Transformの回転に従う).
		ScreenAligned, // 常にカメラ正面を向く.
		YAxisLocked,   // Y軸回転のみカメラへ追従(縦方向は傾けない).
	};

public:
	SpriteObject();
	~SpriteObject() override = default;

	// GameObjectの更新処理を流用する(将来スプライト固有更新を追加する場所).
	void Update() override;

	// 描画フック(Renderer未接続のため現在は何もしない).
	void Draw() override;

public: // Getter・Setter.

	// 画像アセット識別子の設定.
	const std::string& GetImageId() const noexcept { return m_ImageId; }
	void SetImageId(const std::string& ImageId) { m_ImageId = ImageId; }

	// サイズの設定(幅・高さ、ワールド単位).
	const DirectX::XMFLOAT2& GetSize() const noexcept { return m_Size; }
	void SetSize(const DirectX::XMFLOAT2& Size) noexcept { m_Size = Size; }

	// 色の設定(RGBA).
	const DirectX::XMFLOAT4& GetColor() const noexcept { return m_Color; }
	void SetColor(const DirectX::XMFLOAT4& Color) noexcept { m_Color = Color; }

	// UV矩形の設定(left, top, right, bottom).
	const DirectX::XMFLOAT4& GetUVRect() const noexcept { return m_UVRect; }
	void SetUVRect(const DirectX::XMFLOAT4& UVRect) noexcept { m_UVRect = UVRect; }

	// 表示状態の設定.
	bool IsVisible() const noexcept { return m_IsVisible; }
	void SetVisible(bool IsVisible) noexcept { m_IsVisible = IsVisible; }

	// ビルボード種別の設定.
	eBillboard GetBillboard() const noexcept { return m_Billboard; }
	void SetBillboard(eBillboard Billboard) noexcept { m_Billboard = Billboard; }

private:
	std::string           m_ImageId;                        // 画像アセット識別子.
	DirectX::XMFLOAT2     m_Size;       // 幅・高さ(ワールド単位).
	DirectX::XMFLOAT4     m_Color;      // スプライト色(RGBA).
	DirectX::XMFLOAT4     m_UVRect;     // UV矩形(left, top, right, bottom).
	bool                  m_IsVisible;  // 表示状態.
	eBillboard            m_Billboard;  // 向き制御種別.
};
