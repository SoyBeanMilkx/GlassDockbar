#include "LogStore.h"
#include <algorithm>
#include <chrono>

namespace glass::diag {

Inventory LogStore::List(const std::filesystem::path& directory) {
    Inventory result;
    std::error_code error;
    std::filesystem::recursive_directory_iterator it(directory, error), end;
    while (!error && it != end) {
        const auto& path = it->path();
        DWORD attributes = GetFileAttributesW(path.c_str());
        bool skip = attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT);
        if (skip || it.depth() >= 1)
            it.disable_recursion_pending();
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            result.complete = false;
        } else if (!skip && it.depth() == 1 && !(attributes & FILE_ATTRIBUTE_DIRECTORY) &&
                   path.extension() == L".jsonl") {
            auto time = it->last_write_time(error);
            if (!error) {
                auto size = it->file_size(error);
                if (!error)
                    result.files.push_back({path, time, size});
            }
            if (error)
                result.complete = false;
        }
        it.increment(error);
    }
    result.complete &= !error;
    return result;
}

void LogStore::Prune(const std::filesystem::path& directory) noexcept {
    try {
        auto inventory = List(directory);
        auto& files = inventory.files;
        std::uintmax_t total = 0;
        for (const auto& file : files)
            total += file.size;
        std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.time < b.time; });
        auto cutoff = std::filesystem::file_time_type::clock::now() - std::chrono::hours(24 * 7);
        for (const auto& file : files) {
            if (file.time >= cutoff && total <= 50 * 1024 * 1024)
                break;
            std::error_code error;
            if (std::filesystem::remove(file.path, error))
                total -= file.size;
        }
    } catch (...) {
    }
}

bool LogStore::Append(std::string_view text) noexcept {
    try {
        if (!m_file) {
            std::filesystem::create_directories(m_path.parent_path());
            m_file.Reset(CreateFileW(m_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                                     FILE_ATTRIBUTE_NORMAL, nullptr));
            LARGE_INTEGER size{};
            if (!m_file || !GetFileSizeEx(m_file.Get(), &size))
                return false;
            m_bytes = size.QuadPart;
            if (!SetFilePointerEx(m_file.Get(), {}, nullptr, FILE_END))
                return false;
        }
        if (m_file && m_bytes + text.size() > 2 * 1024 * 1024) {
            m_file.Reset();
            auto previous = m_path;
            previous.replace_extension(L"previous.jsonl");
            if (!MoveFileExW(m_path.c_str(), previous.c_str(), MOVEFILE_REPLACE_EXISTING))
                return false;
            Prune(m_path.parent_path().parent_path());
        }
        if (!m_file) {
            m_file.Reset(CreateFileW(m_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                                     FILE_ATTRIBUTE_NORMAL, nullptr));
            if (!m_file)
                return false;
            m_bytes = 0;
        }
        DWORD written = 0;
        if (!WriteFile(m_file.Get(), text.data(), static_cast<DWORD>(text.size()), &written, nullptr) ||
            written != text.size()) {
            LARGE_INTEGER end{};
            end.QuadPart = m_bytes;
            if (SetFilePointerEx(m_file.Get(), end, nullptr, FILE_BEGIN))
                SetEndOfFile(m_file.Get());
            return false;
        }
        m_bytes += written;
        return true;
    } catch (...) {
        return false;
    }
}

bool LogStore::Flush() noexcept {
    return !m_file || FlushFileBuffers(m_file.Get());
}

}
