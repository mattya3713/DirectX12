#include "99_Utility/Serialization/SaveLoadManager.h"

#include <filesystem>

class TestValue final : public ISerializable
{
public:
	int Value{ 0 };
	nlohmann::json Serialize() const override { return {{ "value", Value }}; }
	void Deserialize(const nlohmann::json& Data) override { Value = Data.at("value").get<int>(); }
};

class InvalidUtf8Value final : public ISerializable
{
public:
	nlohmann::json Serialize() const override { return {{ "value", std::string(1, static_cast<char>(0xff)) }}; }
	void Deserialize(const nlohmann::json&) override {}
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
	InvalidUtf8Value invalid{};
	try { SaveLoadManager::Save(file, "bad", invalid); return 6; }
	catch (const nlohmann::json::type_error&) {}
	first.Value = 0;
	if (!SaveLoadManager::Load(file, "first", first) || first.Value != 42) { return 7; }
	return 0;
}
