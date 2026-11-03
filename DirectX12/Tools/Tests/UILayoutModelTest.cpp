#include <cassert>
#include <type_traits>

#include "00_Game/10_Object/30_UIObject/UILayoutModel.h"

static_assert(std::is_aggregate_v<UIElementDesc>);

int main()
{
	UILayoutModel model {};
	const std::string first = model.AddElement("Sprite", "");
	assert(first == "ui1");
	assert(model.Find(first)->Name == first && model.Find(first)->ImageId == "placeholder");
	const std::string second = model.AddElement("Text", "label");
	assert(model.Find(second)->Text == "Text");
	model.Find(first)->Layer = 1;
	const std::string duplicate = model.DuplicateElement(first);
	assert(model.Find(duplicate)->OffsetX == 16.0f && model.Find(duplicate)->OffsetY == 16.0f);
	assert(model.GetSortedIdsByLayer() == std::vector<std::string>({ second, first, duplicate }));
	float x {};
	float y {};
	UILayoutModel::GetPosition(*model.Find(first), 1280.0f, 720.0f, x, y);
	assert(x == 640.0f && y == 360.0f);
	UILayoutModel restored {};
	restored.FromJson(model.ToJson());
	assert(UILayoutModel::Equal(model, restored));
	assert(restored.RemoveElement(first) && !restored.RemoveElement(first));
	assert(restored.DuplicateElement("missing").empty());

	// 要素配列が無い場合は空になり、IDの無い要素は読み飛ばす.
	restored.FromJson(nlohmann::json::object());
	assert(restored.Elements.empty());
	restored.FromJson({ { "elements", nlohmann::json::array({
		{ { "name", "no id" } }, { { "id", "valid" } }
	}) } });
	assert(restored.Elements.size() == 1 && restored.Find("valid") != nullptr);
	assert(restored.Find("valid")->Width == 100.0f);

	// フィールドの型が違うと例外が出て、それ以前の要素は残る.
	bool type_error {};
	try
	{
		restored.FromJson({ { "elements", nlohmann::json::array({
			{ { "id", "first" } }, { { "id", "bad" }, { "width", "invalid" } }
		}) } });
	}
	catch (const nlohmann::json::type_error&)
	{
		type_error = true;
	}
	assert(type_error && restored.Elements.size() == 1 && restored.Find("first") != nullptr);
}
