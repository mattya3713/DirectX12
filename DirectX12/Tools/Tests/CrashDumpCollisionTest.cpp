#include <Windows.h>
#include <DbgHelp.h>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <exception>

static time_t FixedTime(time_t*) { return 1700000000; }
#define time FixedTime
#include "../../SourceCode/99_Utility/Diagnostics/CrashDumpHandler.cpp"
#undef time

int main(int argc, char** argv)
{
    if (argc != 2 || !SetCurrentDirectoryA(argv[1])) { return 1; }
    if (!CreateDirectoryA("Dumps", nullptr)) { return 4; }
    const time_t fixed{ 1700000000 };
    tm local{};
    if (localtime_s(&local, &fixed) != 0) { return 5; }
    char existing[256]{};
    sprintf_s(existing, "Dumps\\crash_%04d%02d%02d_%02d%02d%02d.dmp",
        local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
        local.tm_hour, local.tm_min, local.tm_sec);
    HANDLE original{ CreateFileA(existing, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr) };
    if (original == INVALID_HANDLE_VALUE) { return 6; }
    DWORD written{};
    const bool created{ WriteFile(original, "original", 8, &written, nullptr) != 0 && written == 8 };
    CloseHandle(original);
    if (!created) { return 7; }
    WriteDumpFile(nullptr);
    WriteDumpFile(nullptr);

    original = CreateFileA(existing, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (original == INVALID_HANDLE_VALUE) { return 8; }
    char content[8]{};
    DWORD read{};
    const bool preserved{ ReadFile(original, content, sizeof(content), &read, nullptr) != 0 &&
        read == sizeof(content) && std::memcmp(content, "original", sizeof(content)) == 0 };
    CloseHandle(original);
    if (!preserved) { return 9; }

    WIN32_FIND_DATAA data{};
    HANDLE find{ FindFirstFileA("Dumps\\crash_*.dmp", &data) };
    if (find == INVALID_HANDLE_VALUE) { return 2; }
    int count{ 0 };
    do
    {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            (data.nFileSizeHigh != 0 || data.nFileSizeLow != 0)) { ++count; }
    } while (FindNextFileA(find, &data));
    FindClose(find);
    if (count != 3) { std::printf("Expected three files, found %d\n", count); return 3; }
    return 0;
}
