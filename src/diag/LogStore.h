#pragma once
#include "utils/Handle.h"
#include <filesystem>
#include <string_view>
#include <vector>

namespace glass::diag {

struct Inventory {
    struct File {
        std::filesystem::path path;
        std::filesystem::file_time_type time;
        std::uintmax_t size;
    };
    std::vector<File> files;
    bool complete = true;
};

class LogStore {
public:
    explicit LogStore(std::filesystem::path path) : m_path(std::move(path)) {}
    bool Append(std::string_view text) noexcept;
    bool Flush() noexcept;
    void Release() noexcept {
        m_file.Reset();
    }
    static Inventory List(const std::filesystem::path& directory);
    static void Prune(const std::filesystem::path& directory) noexcept;

private:
    std::filesystem::path m_path;
    Handle m_file;
    std::uint64_t m_bytes = 0;
};

}
