#include <cassert>
#include <string>
#include <utility>

#include "00_Game/10_Object/30_UIObject/UISpriteObject.h"

static_assert(!noexcept(std::declval<UISpriteObject&>().SetImageId(std::declval<const std::string&>())));

int main()
{
	UISpriteObject sprite {};
	assert(sprite.GetImageId().empty());
	const DirectX::XMFLOAT4& initial = sprite.GetUVRect();
	assert(initial.x == 0.0f && initial.y == 0.0f && initial.z == 1.0f && initial.w == 1.0f);

	sprite.SetImageId("ui/test");
	sprite.SetUVRect(DirectX::XMFLOAT4 { 0.1f, 0.2f, 0.3f, 0.4f });
	assert(sprite.GetImageId() == "ui/test");
	const DirectX::XMFLOAT4& updated = sprite.GetUVRect();
	assert(updated.x == 0.1f && updated.y == 0.2f && updated.z == 0.3f && updated.w == 0.4f);
}
