#include <cassert>

#include "00_Game/10_Object/30_UIObject/UIObject.h"

int main()
{
	UIObject ui {};
	assert(ui.GetPosition().x == 0.0f && ui.GetPosition().y == 0.0f);
	assert(ui.GetSize().x == 32.0f && ui.GetSize().y == 32.0f);
	assert(ui.GetRotationDeg() == 0.0f && ui.GetLayer() == 0 && ui.IsVisible());
	assert(ui.GetColor().x == 1.0f && ui.GetColor().y == 1.0f && ui.GetColor().z == 1.0f && ui.GetColor().w == 1.0f);
	ui.SetPosition({ 3.0f, 4.0f });
	ui.SetSize({ 5.0f, 6.0f });
	ui.SetRotationDeg(45.0f);
	ui.SetLayer(2);
	ui.SetColor({ 0.1f, 0.2f, 0.3f, 0.4f });
	ui.SetVisible(false);
	assert(ui.GetPosition().x == 3.0f && ui.GetPosition().y == 4.0f);
	assert(ui.GetSize().x == 5.0f && ui.GetSize().y == 6.0f);
	assert(ui.GetRotationDeg() == 45.0f && ui.GetLayer() == 2 && !ui.IsVisible());
	assert(ui.GetColor().x == 0.1f && ui.GetColor().y == 0.2f && ui.GetColor().z == 0.3f && ui.GetColor().w == 0.4f);
	ui.Update();
	ui.Draw();
}
