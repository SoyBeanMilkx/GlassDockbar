#include "Service.h"
#include "diag/Control.h"
#include "diag/Format.h"
#include "diag/Log.h"
#include "diag/LogStore.h"
#include "utils/Handle.h"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <vector>

namespace glass::diag {
namespace {

std::uint32_t Crc(std::string_view text) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> values{};
        for (unsigned i = 0; i < values.size(); ++i) {
            auto crc = i;
            for (unsigned bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
            values[i] = crc;
        }
        return values;
    }();
    std::uint32_t crc = 0xffffffff;
    for (unsigned char value : text)
        crc = (crc >> 8) ^ table[(crc ^ value) & 255];
    return crc ^ 0xffffffff;
}

class Archive {
public:
    explicit Archive(const std::filesystem::path& path)
        : m_file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL,
                             nullptr)) {
        if (!m_file)
            throw std::runtime_error("Cannot create diagnostic archive");
    }
    void Add(std::string name, std::string_view contents) {
        Item item{std::move(name), Crc(contents), static_cast<std::uint32_t>(contents.size()), m_position};
        U32(0x04034b50);
        U16(20);
        U16(0x800);
        U16(0);
        U16(0);
        U16(0x21);
        U32(item.crc);
        U32(item.size);
        U32(item.size);
        U16(item.name.size());
        U16(0);
        Bytes(item.name);
        Bytes(contents);
        m_items.push_back(std::move(item));
    }
    void Finish() {
        auto offset = m_position;
        for (auto& item : m_items) {
            U32(0x02014b50);
            U16(20);
            U16(20);
            U16(0x800);
            U16(0);
            U16(0);
            U16(0x21);
            U32(item.crc);
            U32(item.size);
            U32(item.size);
            U16(item.name.size());
            U16(0);
            U16(0);
            U16(0);
            U16(0);
            U32(0);
            U32(item.offset);
            Bytes(item.name);
        }
        auto size = m_position - offset;
        U32(0x06054b50);
        U16(0);
        U16(0);
        U16(m_items.size());
        U16(m_items.size());
        U32(size);
        U32(offset);
        U16(0);
        if (!FlushFileBuffers(m_file.Get()))
            throw std::runtime_error("Cannot flush diagnostic archive");
    }

private:
    void Bytes(std::string_view bytes) {
        DWORD written = 0;
        if (!WriteFile(m_file.Get(), bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) ||
            written != bytes.size())
            throw std::runtime_error("Cannot write diagnostic archive");
        m_position += written;
    }
    void U16(std::uint16_t value) {
        Bytes({reinterpret_cast<const char*>(&value), sizeof(value)});
    }
    void U32(std::uint32_t value) {
        Bytes({reinterpret_cast<const char*>(&value), sizeof(value)});
    }
    struct Item {
        std::string name;
        std::uint32_t crc, size, offset;
    };
    Handle m_file;
    std::uint32_t m_position = 0;
    std::vector<Item> m_items;
};

std::string Snapshot(const std::filesystem::path& path) {
    Handle file(CreateFileW(path.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, nullptr));
    LARGE_INTEGER size{};
    if (!file || !GetFileSizeEx(file.Get(), &size) || size.QuadPart > 3 * 1024 * 1024)
        throw std::runtime_error("Log unavailable or oversized");
    std::string text(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    if (!ReadFile(file.Get(), text.data(), static_cast<DWORD>(text.size()), &read, nullptr))
        throw std::runtime_error("Cannot snapshot log");
    text.resize(read);
    auto complete = text.find_last_of('\n');
    text.resize(complete == std::string::npos ? 0 : complete + 1);
    return text;
}

}

std::filesystem::path ExportReport() {
    bool flushed = Flush();
    auto directory = Directory();
    LogStore::Prune(directory);
    auto reports = directory.parent_path().parent_path() / L"reports";
    std::filesystem::create_directories(reports);
    SYSTEMTIME time{};
    GetSystemTime(&time);
    wchar_t name[128]{};
    std::swprintf(name, std::size(name), L"GlassDockbar-%04u%02u%02u-%02u%02u%02u-%03u-%lu.zip", time.wYear,
                  time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond, time.wMilliseconds,
                  GetCurrentProcessId());
    auto target = reports / name;
    bool created = false;
    try {
        Archive archive(target);
        created = true;
        archive.Add("environment.json", Environment());
        auto inventory = LogStore::List(directory);
        auto& files = inventory.files;
        std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.time > b.time; });
        auto omitted = files.size() > 4096 ? files.size() - 4096 : 0;
        if (omitted)
            files.resize(4096);
        std::string manifest = "{\"schema\":1,\"snapshot\":\"best_effort\",\"local_writer_flushed\":" +
                               std::string(flushed ? "true" : "false") +
                               ",\"enumeration_complete\":" + (inventory.complete ? "true" : "false") +
                               ",\"omitted_file_limit\":" + std::to_string(omitted) + ",\"files\":[";
        std::string errors;
        size_t total = 0;
        bool first = true;
        for (const auto& file : files) {
            auto relative = Utf8(file.path.lexically_relative(directory).generic_wstring());
            if (!first)
                manifest += ',';
            first = false;
            manifest += "{\"name\":" + Quote(relative);
            std::string text;
            try {
                text = Snapshot(file.path);
                if (total + text.size() > 50 * 1024 * 1024)
                    throw std::runtime_error("Archive byte limit reached");
            } catch (const std::exception& error) {
                manifest += ",\"included\":false,\"reason\":" + Quote(error.what()) + '}';
                continue;
            }
            archive.Add("logs/" + relative, text);
            total += text.size();
            size_t begin = 0;
            while (begin < text.size() && errors.size() < 1024 * 1024) {
                auto end = text.find('\n', begin);
                auto line = std::string_view(text).substr(begin, end - begin);
                if (line.find("\"level\":\"error\"") != std::string_view::npos ||
                    line.find("\"event\":\"stream.loss\"") != std::string_view::npos)
                    errors.append(line).append("\n");
                begin = end + 1;
            }
            manifest += ",\"included\":true,\"bytes\":" + std::to_string(text.size()) + '}';
        }
        archive.Add("manifest.json", manifest + "]}\n");
        archive.Add("errors.jsonl", errors);
        archive.Add(
            "README.txt",
            "GlassDockbar diagnostic snapshot (UTF-8, UTC)\r\n"
            "environment.json: current OS, graphics, selected host modules and validated settings\r\n"
            "logs/: per-process/module events; correlate operation, parent, pid and process_start\r\n"
            "errors.jsonl: bounded error/loss index, not necessarily the root cause\r\n"
            "manifest.json: included/skipped files; active or suspended hosts may have pending records\r\n"
            "No dumps, screenshots, window titles, search input, raw INI or console output are included\r\n"
            "Review this local archive before sharing; nothing is uploaded automatically\r\n");
        archive.Finish();
    } catch (...) {
        if (created)
            DeleteFileW(target.c_str());
        throw;
    }
    Write(Level::Info, "diag", "report.created");
    return target;
}

}
