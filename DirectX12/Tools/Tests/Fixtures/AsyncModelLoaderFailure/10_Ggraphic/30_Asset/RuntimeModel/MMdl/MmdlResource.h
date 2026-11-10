#pragma once
#include <filesystem>
#include <exception>
extern thread_local bool g_FailNextAllocation;
class TestFailure : public std::exception {
public:
 const char* what() const noexcept override { return "This is a deliberately long error message that cannot fit in the small string optimization buffer and must allocate storage for the asynchronous failure report."; }
};
class MmdlResource final {
public:
 explicit MmdlResource(const std::filesystem::path& Path) : path_{Path} {}
 void LoadFromFiles() { if (path_ == "fail_oom") { g_FailNextAllocation = true; throw TestFailure{}; } if (path_ == "fail_normal") { throw TestFailure{}; } }
 void PrepareTextures() {}
private:
 std::filesystem::path path_;
};
