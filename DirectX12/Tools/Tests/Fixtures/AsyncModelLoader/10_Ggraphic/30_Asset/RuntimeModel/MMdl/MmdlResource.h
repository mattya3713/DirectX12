#pragma once
#include <atomic>
#include <filesystem>
#include <stdexcept>
class MmdlResource final {
public:
    inline static std::atomic<int> Parses{};
    inline static std::atomic<int> Prepares{};
    explicit MmdlResource(const std::filesystem::path& path) : m_Path(path) {}
    void LoadFromFiles() {
        if (m_Path == "fail") { throw std::runtime_error("expected CPU fixture failure"); }
        ++Parses;
    }
    void PrepareTextures() { ++Prepares; }
private:
    std::filesystem::path m_Path;
};