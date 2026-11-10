#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MotionDatabase.h"

#include <fstream>
#include <type_traits>
#if defined(_DEBUG)
#include <crtdbg.h>
#endif

static_assert(!std::is_copy_constructible_v<MotionDatabase>);
static_assert(!std::is_copy_assignable_v<MotionDatabase>);
static_assert(std::is_nothrow_move_constructible_v<MotionDatabase>);
static_assert(std::is_nothrow_move_assignable_v<MotionDatabase>);
#if !defined(MOTION_USE_REAL_FILEMANAGER)
// 読み込み後の状態を確認するため、テスト用のJSONだけを読む.
nlohmann::json FileManager::JsonLoad(const std::filesystem::path& path)
{
	std::ifstream input{ path };
	return nlohmann::json::parse(input);
}
#endif

int wmain(int argc, wchar_t** argv)
{
#if defined(_DEBUG)
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
#endif
	if (argc != 2 && argc != 3) { return 1; }
	if (argc == 3)
	{
		const std::filesystem::path production_path{ argv[2] };
		std::ifstream input{ production_path };
		if (!input || nlohmann::json::parse(input, nullptr, false).is_discarded()) { return 11; }
		MotionDatabase production{};
		try { production.Load(production_path); } catch (const std::exception&) { return 12; }
		if (production.GetClips().empty() || production.GetSamples().empty()) { return 13; }
		const auto& first{ production.GetSamples().front() };
		if (!production.Nearest(first.Clip, first.Time)) { return 14; }
	}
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
	std::array<float, 32> query{};
	database.SetTrajectory(query, 2.0f, 3.0f);
	if (query[18] != 2.0f || query[19] != 3.0f || std::fabs(query[20] - 0.2f) > 0.0001f ||
		std::fabs(query[21] - 0.3f) > 0.0001f || query[22] != 0.0f || query[23] != 1.0f) { return 8; }
	const auto* sample{ database.Search(query, true) };
	if (!sample || database.Cost(*sample, {}) != 0.0f || database.Cost(*sample, query) <= 0.0f ||
		database.Search(query, false) || database.Nearest(0, 0.5f) != sample || database.Nearest(1, 0.0f)) { return 9; }
	query[0] = std::numeric_limits<float>::quiet_NaN();
	if (database.Search(query, true)) { return 10; }
	data["sample_count"] = 2;
	{
		std::ofstream file{ path };
		if (!file || !(file << data)) { return 6; }
	}
	bool threw{ false };
	try { database.Load(path); } catch (const std::exception&) { threw = true; }
	if (!threw || database.GetClips().size() != 1 || database.GetClips()[0].Name != "second" ||
		database.GetSamples().size() != 1 || !database.Search({}, true)) { return 7; }
	// 後続に正の時刻があっても、負の時刻を含むデータは読み込まない.
	row["time"] = -0.5f;
	data["clips"][0]["samples"] = nlohmann::json::array({ row, {{ "time", 0.0f }, { "values", std::array<float, 32>{} }} });
	{
		std::ofstream file{ path };
		if (!file || !(file << data)) { return 17; }
	}
	threw = false;
	try { database.Load(path); } catch (const std::exception&) { threw = true; }
	if (!threw || database.GetClips().size() != 1 || database.GetClips()[0].Name != "second" ||
		database.GetSamples().size() != 1) { return 18; }
	// Debugでは同梱JSONライブラリが構文エラー時にアサートする.
#if !defined(_DEBUG)
	// 構文が壊れたデータも既存のデータを変更しない.
	{
		std::ofstream file{ path };
		if (!file || !(file << "{")) { return 15; }
	}
	threw = false;
	try { database.Load(path); } catch (const std::exception&) { threw = true; }
	if (!threw || database.GetClips().size() != 1 || database.GetClips()[0].Name != "second" ||
		database.GetSamples().size() != 1 || !database.Search({}, true)) { return 16; }
#endif
	return 0;
}
