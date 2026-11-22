#include "Error.h"
#include <cstdio>

namespace glass {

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
