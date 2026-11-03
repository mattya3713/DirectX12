#include <cassert>
#include <string>
#include <utility>

#include "00_Game/10_Object/20_SpriteObject/SpriteObject.h"

static_assert(!noexcept(std::declval<SpriteObject&>().SetImageId(std::declval<const std::string&>())));

int main()
{
	SpriteObject sprite{};
	assert(sprite.GetImageId().empty());
	assert(sprite.GetSize().x == 1.0f && sprite.GetSize().y == 1.0f);
	assert(sprite.GetColor().x == 1.0f && sprite.GetColor().w == 1.0f);
	assert(sprite.GetUVRect().x == 0.0f && sprite.GetUVRect().z == 1.0f);
	assert(sprite.IsVisible());
	assert(sprite.GetBillboard() == SpriteObject::eBillboard::None);
	sprite.SetImageId("test-image");
	sprite.SetSize({ 2.0f, 3.0f });
	sprite.SetVisible(false);
	sprite.SetBillboard(SpriteObject::eBillboard::YAxisLocked);
	assert(sprite.GetImageId() == "test-image");
	assert(sprite.GetSize().x == 2.0f && sprite.GetSize().y == 3.0f);
	assert(!sprite.IsVisible());
	assert(sprite.GetBillboard() == SpriteObject::eBillboard::YAxisLocked);
}
