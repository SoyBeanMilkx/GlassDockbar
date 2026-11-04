#include "Logging.h"
#include "Handle.h"
#include "Paths.h"
#include <cstdio>

namespace glass {

void Log(std::wstring_view message, HRESULT result) noexcept {
    wchar_t buffer[1024]{};
    std::swprintf(buffer, std::size(buffer), L"[GlassDockbar:%lu] %.*ls (0x%08lX)\n", GetCurrentThreadId(),
                  static_cast<int>(message.size()), message.data(), static_cast<unsigned long>(result));
    OutputDebugStringW(buffer);
    try {
        auto directory = LogDirectory();
        if (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
            return;
        auto path = directory + L"\\module-" + std::to_wstring(GetCurrentProcessId()) + L".log";
        Handle file(CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (file) {
            char text[4096]{};
            int count = WideCharToMultiByte(CP_UTF8, 0, buffer, -1, text, sizeof(text), nullptr, nullptr);
            DWORD written = 0;
            if (count > 1) {
                WriteFile(file.Get(), text, count - 1, &written, nullptr);
            }
        }
    } catch (...) {
        // Logging must never interrupt the host or fall back to another disk location.
    }
}

std::wstring ErrorText(HRESULT result) {
    wchar_t buffer[512]{};
    DWORD code = HRESULT_FACILITY(result) == FACILITY_WIN32 ? HRESULT_CODE(result) : result;
    // Controller logs use English; localized wide text can stop redirected CRT streams.
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code,
                   MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), buffer,
                   static_cast<DWORD>(std::size(buffer)), nullptr);
    wchar_t hex[16]{};
    std::swprintf(hex, std::size(hex), L"0x%08lX", static_cast<unsigned long>(result));
    return std::wstring(hex) + L" " + buffer;
}

}
