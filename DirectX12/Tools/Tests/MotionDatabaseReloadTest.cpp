#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MotionDatabase.h"

#include <fstream>

// 読み込み後の状態を確認するため、テスト用のJSONだけを読む.
nlohmann::json FileManager::JsonLoad(const std::filesystem::path& path)
{
	std::ifstream input{ path };
	return nlohmann::json::parse(input);
}

int wmain(int argc, wchar_t** argv)
{
	if (argc != 2) { return 1; }
	const std::filesystem::path path{ argv[1] };
	std::error_code error{};
	if (std::filesystem::exists(path, error) || error) { return 1; }
	nlohmann::json row{ { "time", 0.0f }, { "values", std::array<float, 32>{} } };
	nlohmann::json clip{ { "clip", "first" }, { "valid_end", 1.0f }, { "kind", "idle" },
		{ "canonical_forward_xz", { 0.0f, 1.0f } }, { "samples", nlohmann::json::array({ row }) } };
	std::array<float, 32> unit{};
	unit.fill(1.0f);
	nlohmann::json data{ { "version", 1 }, { "dimensions", 32 }, { "scale", unit }, { "weights", unit },
		{ "horizons", { 0.1f, 0.2f, 0.3f } }, { "player_scale", 1.36f },
		{ "clips", nlohmann::json::array({ clip }) }, { "sample_count", 1 } };
	{
		std::ofstream file{ path };
		if (!file || !(file << data)) { return 2; }
	}
	MotionDatabase database{};
	try { database.Load(path); } catch (const std::exception&) { return 3; }
	if (database.GetClips().size() != 1 || database.GetClips()[0].Name != "first") { return 3; }
	data["clips"][0]["clip"] = "second";
	{
		std::ofstream file{ path };
		if (!file || !(file << data)) { return 4; }
	}
	try { database.Load(path); } catch (const std::exception&) { return 5; }
	if (database.GetClips().size() != 1 || database.GetClips()[0].Name != "second" ||
		database.GetSamples().size() != 1 || database.GetSamples()[0].Clip != 0) { return 5; }
	data["sample_count"] = 2;
	{
		std::ofstream file{ path };
		if (!file || !(file << data)) { return 6; }
	}
	bool threw{ false };
	try { database.Load(path); } catch (const std::exception&) { threw = true; }
	if (!threw || database.GetClips().size() != 1 || database.GetClips()[0].Name != "second" ||
		database.GetSamples().size() != 1 || !database.Search({}, true)) { return 7; }
	return 0;
}