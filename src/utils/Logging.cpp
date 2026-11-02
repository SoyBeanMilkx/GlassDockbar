#include "Logging.h"
#include "Handle.h"
#include <cstdio>

namespace glass {

void Log(std::wstring_view message, HRESULT result) noexcept {
    wchar_t buffer[1024]{};
    std::swprintf(buffer, std::size(buffer), L"[GlassDockbar:%lu] %.*ls (0x%08lX)\n", GetCurrentThreadId(),
                  static_cast<int>(message.size()), message.data(), static_cast<unsigned long>(result));
    OutputDebugStringW(buffer);
    wchar_t directory[32768]{};
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", directory, std::size(directory));
    if (!length || length >= std::size(directory)) {
        return;
    }
    wchar_t path[32768]{};
    std::swprintf(path, std::size(path), L"%ls\\GlassDockbar", directory);
    CreateDirectoryW(path, nullptr);
    std::swprintf(path, std::size(path), L"%ls\\GlassDockbar\\module-%lu.log", directory,
                  GetCurrentProcessId());
    Handle file(CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr));
    if (file) {
        char text[4096]{};
        int count = WideCharToMultiByte(CP_UTF8, 0, buffer, -1, text, sizeof(text), nullptr, nullptr);
        DWORD written = 0;
        if (count > 1) {
            WriteFile(file.Get(), text, count - 1, &written, nullptr);
        }
    }
}

std::wstring ErrorText(HRESULT result) {
    wchar_t buffer[512]{};
    DWORD code = HRESULT_FACILITY(result) == FACILITY_WIN32 ? HRESULT_CODE(result) : result;
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0, buffer,
                   static_cast<DWORD>(std::size(buffer)), nullptr);
    wchar_t hex[16]{};
    std::swprintf(hex, std::size(hex), L"0x%08lX", static_cast<unsigned long>(result));
    return std::wstring(hex) + L" " + buffer;
}

}
