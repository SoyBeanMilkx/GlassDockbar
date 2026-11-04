#include "Paths.h"
#include <stdexcept>
#include <windows.h>

namespace glass {
namespace {

std::wstring ImageDirectory(HMODULE module) {
    wchar_t path[32768]{};
    DWORD length = GetModuleFileNameW(module, path, std::size(path));
    if (!length || length >= std::size(path))
        throw std::runtime_error("Cannot resolve module path");
    std::wstring value(path, length);
    return value.substr(0, value.find_last_of(L'\\'));
}

}

std::wstring LogDirectory() {
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&LogDirectory), &module))
        throw std::runtime_error("Cannot resolve logging module");
    auto directory = ImageDirectory(module);
    auto separator = directory.find_last_of(L'\\');
    if (module != GetModuleHandleW(nullptr) && _wcsicmp(directory.c_str() + separator + 1, L"lib") == 0)
        directory.resize(separator);
    return directory + L"\\logs";
}

}
