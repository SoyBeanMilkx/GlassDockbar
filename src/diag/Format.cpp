#include "Format.h"
#include "Control.h"
#include <algorithm>
#include <cstdio>
#include <cwctype>

namespace glass::diag {

std::string Utf8(std::wstring_view value) {
    if (value.empty())
        return {};
    int length = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0,
                                     nullptr, nullptr);
    std::string text(length, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), text.data(), length,
                        nullptr, nullptr);
    return text;
}

std::string Quote(std::string_view value) {
    std::string result = "\"";
    for (unsigned char c : value) {
        if (c == '"' || c == '\\') {
            result += '\\';
            result += static_cast<char>(c);
        } else if (c < 32) {
            char escape[7]{};
            std::snprintf(escape, sizeof(escape), "\\u%04x", c);
            result += escape;
        } else {
            result += static_cast<char>(c);
        }
    }
    return result + '"';
}

std::string Hex(std::uint64_t value) {
    char text[24]{};
    std::snprintf(text, sizeof(text), "0x%08llX", static_cast<unsigned long long>(value));
    return text;
}

std::string Sanitize(std::wstring_view value) {
    std::wstring text(value);
    auto replace = [&](std::wstring from, std::wstring_view to) {
        if (from.empty())
            return;
        std::wstring lower = text;
        std::transform(lower.begin(), lower.end(), lower.begin(), towlower);
        std::transform(from.begin(), from.end(), from.begin(), towlower);
        for (size_t at = 0; (at = lower.find(from, at)) != std::wstring::npos; at += to.size()) {
            text.replace(at, from.size(), to);
            lower.replace(at, from.size(), to);
        }
    };
    replace(Directory().parent_path().parent_path().wstring(), L"<APP>");
    wchar_t path[32768]{};
    if (GetEnvironmentVariableW(L"USERPROFILE", path, std::size(path)))
        replace(path, L"<USER>");
    if (GetWindowsDirectoryW(path, std::size(path)))
        replace(path, L"<WINDOWS>");
    return Utf8(text);
}

std::string Format(const Record& record, std::uint64_t processStart, std::string_view module) {
    constexpr const char* levels[]{"trace", "info", "warning", "error"};
    constexpr const char* kinds[]{"none", "hresult", "win32", "exit"};
    FILETIME fileTime{static_cast<DWORD>(record.utc), static_cast<DWORD>(record.utc >> 32)};
    SYSTEMTIME time{};
    FileTimeToSystemTime(&fileTime, &time);
    char utc[32]{};
    std::snprintf(utc, sizeof(utc), "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ", time.wYear, time.wMonth, time.wDay,
                  time.wHour, time.wMinute, time.wSecond, time.wMilliseconds);
    return "{\"schema\":1,\"utc\":" + Quote(utc) + ",\"ticks_ms\":" + std::to_string(record.ticks) +
           ",\"pid\":" + std::to_string(GetCurrentProcessId()) +
           ",\"process_start\":" + Quote(Hex(processStart)) + ",\"tid\":" + std::to_string(record.thread) +
           ",\"module\":" + Quote(module) + ",\"sequence\":" + std::to_string(record.sequence) +
           ",\"operation\":" + Quote(Hex(record.context.operation)) +
           ",\"parent\":" + Quote(Hex(record.context.parent)) +
           ",\"level\":" + Quote(levels[static_cast<unsigned>(record.level)]) +
           ",\"component\":" + Quote(record.component) + ",\"event\":" + Quote(record.event) +
           ",\"code_kind\":" + Quote(kinds[static_cast<unsigned>(record.code.kind)]) +
           ",\"code\":" + Quote(Hex(record.code.value)) + ",\"detail\":" + Quote(Sanitize(record.detail)) +
           ",\"truncated\":" + (record.truncated ? "true" : "false") + "}\n";
}

}
