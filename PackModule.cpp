#include "utils/Compression.h"
#include "utils/Handle.h"
#include <cstdio>

namespace {

HRESULT Pack(const wchar_t* source, const wchar_t* destination) {
    glass::Handle input(CreateFileW(source, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!input)
        return HRESULT_FROM_WIN32(GetLastError());
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(input.Get(), &size))
        return HRESULT_FROM_WIN32(GetLastError());
    if (size.QuadPart <= 0 || size.QuadPart > static_cast<LONGLONG>(glass::MaxUnpackedSize))
        return HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);
    std::vector<BYTE> bytes(static_cast<size_t>(size.QuadPart)), packed;
    DWORD count = 0;
    if (!ReadFile(input.Get(), bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr))
        return HRESULT_FROM_WIN32(GetLastError());
    if (count != bytes.size())
        return HRESULT_FROM_WIN32(ERROR_HANDLE_EOF);
    HRESULT hr = glass::PackData(bytes, packed);
    if (FAILED(hr))
        return hr;
    glass::Handle output(
        CreateFileW(destination, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!output)
        return HRESULT_FROM_WIN32(GetLastError());
    if (!WriteFile(output.Get(), packed.data(), static_cast<DWORD>(packed.size()), &count, nullptr))
        return HRESULT_FROM_WIN32(GetLastError());
    if (count != packed.size())
        return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
    return FlushFileBuffers(output.Get()) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3)
        return 1;
    HRESULT hr = Pack(argv[1], argv[2]);
    if (FAILED(hr))
        std::fwprintf(stderr, L"Cannot pack %ls: 0x%08lX\n", argv[1], static_cast<unsigned long>(hr));
    return FAILED(hr) ? 1 : 0;
}
