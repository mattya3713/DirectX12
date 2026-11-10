#include "99_Utility/FileManager/FileManager.h"

#include <filesystem>
#include <fstream>
#include <string>

int main(int argc, char** argv)
{
    if (argc != 2) { return 1; }
    const std::filesystem::path directory{ argv[1] };
    if (!FileManager::JsonLoad(directory / "missing.json").is_null()) { return 2; }
    const auto file{ directory / "data.json" };
    { std::ofstream empty{ file }; }
    if (!FileManager::JsonLoad(file).is_null()) { return 3; }
    try
    {
        if (!FileManager::JsonLoad(directory).is_null()) { return 4; }
    }
    catch (const std::filesystem::filesystem_error&) { return 5; }
    try
    {
        if (!FileManager::JsonLoad(directory / std::string(300, 'x')).is_null()) { return 7; }
    }
    catch (const std::filesystem::filesystem_error&) { return 8; }
    { std::ofstream output{ file }; output << "{\"value\":42}"; }
    const auto data{ FileManager::JsonLoad(file) };
    if (!data.is_object() || data.at("value") != 42) { return 6; }
#if !defined(_DEBUG)
    // 構文エラーは空のJSONとして扱う.
    { std::ofstream output{ file }; output << "{"; }
    if (!FileManager::JsonLoad(file).is_null()) { return 9; }
#endif
    return 0;
}
