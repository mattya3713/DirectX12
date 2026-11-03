#include "99_Utility/FileManager/FileManager.h"

#include <Windows.h>
#include <fstream>
#include <iterator>
#include <string>

int main(int argc, char** argv)
{
    if (argc != 2) { return 1; }
    const std::filesystem::path file{ std::filesystem::path{ argv[1] } / "data.json" };
    if (!FileManager::JsonSave(file, nlohmann::json{{ "value", 42 }})) { return 2; }
    const auto read_file = [&file]() {
        std::ifstream input{ file, std::ios::binary };
        return std::string{ std::istreambuf_iterator<char>{ input }, std::istreambuf_iterator<char>{} };
    };
    const std::string original{ read_file() };
    const nlohmann::json expected{{ "value", 42 }};
    if (original != expected.dump(2) + "\r\n") { return 3; }
    try
    {
        const nlohmann::json invalid{{ "value", std::string(1, static_cast<char>(0xff)) }};
        FileManager::JsonSave(file, invalid);
        return 4;
    }
    catch (const nlohmann::json::type_error&) {}
    if (read_file() != original) { return 5; }
    HANDLE locked{ CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
    if (locked == INVALID_HANDLE_VALUE) { return 6; }
    const bool saved{ FileManager::JsonSave(file, nlohmann::json{{ "value", 99 }}) };
    CloseHandle(locked);
    if (saved || read_file() != original) { return 7; }
    const nlohmann::json large{{ "value", std::string(1048600, 'x') }};
    if (!FileManager::JsonSave(file, large) || read_file() != large.dump(2) + "\r\n") { return 9; }
    for (const auto& entry : std::filesystem::directory_iterator{ file.parent_path() })
    {
        if (entry.path().filename().wstring().find(L".senzan_save_") == 0) { return 8; }
    }
    return 0;
}
