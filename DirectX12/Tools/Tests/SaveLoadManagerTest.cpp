#include "99_Utility/Serialization/SaveLoadManager.h"

#include "99_Utility/Serialization/ISerializable.h"

#include <filesystem>
#include <map>
#include <Windows.h>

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
	HANDLE locked{ CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
	if (locked == INVALID_HANDLE_VALUE) { return 8; }
	first.Value = 99;
	const bool saved{ SaveLoadManager::Save(file, "first", first) };
	CloseHandle(locked);
	if (saved) { return 9; }
	first.Value = 0;
	if (!SaveLoadManager::Load(file, "first", first) || first.Value != 42) { return 10; }
	TestValue alpha{};
	TestValue beta{};
	TestValue missing{};
	alpha.Value = 23;
	beta.Value = 31;
	missing.Value = 99;
	const std::map<std::string, const ISerializable*> save_objects{
		{ "alpha", &alpha }, { "beta", &beta }, { "ignored", nullptr }, { "", &alpha }
	};
	if (!SaveLoadManager::SaveAll(file, save_objects)) { return 12; }
	alpha.Value = 0;
	beta.Value = 0;
	const std::map<std::string, ISerializable*> load_objects{
		{ "alpha", &alpha }, { "beta", &beta }, { "missing", &missing }, { "ignored", nullptr }
	};
	if (SaveLoadManager::LoadAll(file, load_objects) || alpha.Value != 23 || beta.Value != 31 || missing.Value != 99) { return 13; }
	const std::map<std::string, ISerializable*> complete_objects{ { "alpha", &alpha }, { "beta", &beta } };
	if (!SaveLoadManager::LoadAll(file, complete_objects)) { return 14; }
	if (!SaveLoadManager::Load(file, "first", first) || first.Value != 42) { return 15; }
	if (SaveLoadManager::Load(file, "ignored", missing)) { return 16; }
	for (const auto& entry : std::filesystem::directory_iterator(directory))
	{
		if (entry.path().filename().wstring().find(L".senzan_save_") == 0) { return 11; }
	}
	return 0;
}
