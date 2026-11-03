#include "UIObject.h"

// 初期化.
UIObject::UIObject() noexcept
	: m_Position    { 0.0f, 0.0f }
	, m_Size        { 32.0f, 32.0f }
	, m_RotationDeg { 0.0f }
	, m_Layer       { 0 }
	, m_Color       { 1.0f, 1.0f, 1.0f, 1.0f }
	, m_IsVisible   { true }
{
}

// 終了.
UIObject::~UIObject() = default;

// 更新.
void UIObject::Update()
{
}

// 描画(Renderer未接続).
void UIObject::Draw()
{
}
