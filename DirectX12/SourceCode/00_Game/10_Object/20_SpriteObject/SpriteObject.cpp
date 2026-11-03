#include "SpriteObject.h"

// 初期化.
SpriteObject::SpriteObject()
	: m_ImageId   {}
	, m_Size      { 1.0f, 1.0f }
	, m_Color     { 1.0f, 1.0f, 1.0f, 1.0f }
	, m_UVRect    { 0.0f, 0.0f, 1.0f, 1.0f }
	, m_IsVisible { true }
	, m_Billboard { eBillboard::None }
{
}

// GameObject側のTransform更新を流用する(スプライト固有の更新は将来追加).
void SpriteObject::Update()
{
	GameObject::Update();
}

// Renderer未接続のため現在は何もしない.
void SpriteObject::Draw()
{
}
