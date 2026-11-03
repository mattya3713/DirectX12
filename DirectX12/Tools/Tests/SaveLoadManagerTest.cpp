#include "99_Utility/Serialization/SaveLoadManager.h"

#include <filesystem>

class TestValue final : public ISerializable
{
public:
	int Value{ 0 };
	nlohmann::json Serialize() const override { return {{ "value", Value }}; }
	void Deserialize(const nlohmann::json& Data) override { Value = Data.at("value").get<int>(); }
};

int main(int argc, char** argv)
{
	if (argc != 2) { return 1; }
	const std::filesystem::path directory{ argv[1] };
	const std::filesystem::path file{ directory / "data.json" };
	TestValue first{};
	first.Value = 42;
	if (!SaveLoadManager::Save(file, "first", first)) { return 2; }
	TestValue second{};
	second.Value = 17;
	if (!SaveLoadManager::Save(file, "second", second)) { return 3; }
	first.Value = 0;
	if (!SaveLoadManager::Load(file, "first", first) || first.Value != 42) { return 4; }
	if (SaveLoadManager::Save(directory / "missing" / "data.json", "first", first)) { return 5; }
	return 0;
}
