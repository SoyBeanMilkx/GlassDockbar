#include "FileHash.h"
#include "Handle.h"
#include <wincrypt.h>

namespace glass {
namespace {

template <class Append> HRESULT ComputeHash(FileDigest& digest, Append append) {
    HCRYPTPROV provider = 0;
    HCRYPTHASH hash = 0;
    if (!CryptAcquireContextW(&provider, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT))
        return HRESULT_FROM_WIN32(GetLastError());
    HRESULT hr = S_OK;
    if (!CryptCreateHash(provider, CALG_SHA_256, 0, 0, &hash)) {
        hr = HRESULT_FROM_WIN32(GetLastError());
    } else {
        hr = append(hash);
        DWORD size = static_cast<DWORD>(digest.size());
        if (SUCCEEDED(hr) && !CryptGetHashParam(hash, HP_HASHVAL, digest.data(), &size, 0))
            hr = HRESULT_FROM_WIN32(GetLastError());
        CryptDestroyHash(hash);
    }
    CryptReleaseContext(provider, 0);
    return hr;
}

}

HRESULT HashOpenFile(HANDLE file, FileDigest& digest) {
    return ComputeHash(digest, [&](HCRYPTHASH hash) {
        std::array<BYTE, 65536> buffer;
        DWORD count = 0;
        for (;;) {
            if (!ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr))
                return HRESULT_FROM_WIN32(GetLastError());
            if (!count)
                return S_OK;
            if (!CryptHashData(hash, buffer.data(), count, 0))
                return HRESULT_FROM_WIN32(GetLastError());
        }
    });
}

HRESULT HashBytes(std::span<const BYTE> bytes, FileDigest& digest) {
    if (bytes.size() > MAXDWORD)
        return E_INVALIDARG;
    return ComputeHash(digest, [&](HCRYPTHASH hash) {
        return CryptHashData(hash, bytes.data(), static_cast<DWORD>(bytes.size()), 0)
                   ? S_OK
                   : HRESULT_FROM_WIN32(GetLastError());
    });
}

HRESULT HashFile(const std::filesystem::path& path, FileDigest& digest) {
    Handle file(CreateFileW(path.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                            FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    return file ? HashOpenFile(file.Get(), digest) : HRESULT_FROM_WIN32(GetLastError());
}

std::wstring DigestText(const FileDigest& digest) {
    constexpr wchar_t hex[] = L"0123456789abcdef";
    std::wstring result;
    result.reserve(digest.size() * 2);
    for (BYTE byte : digest) {
        result += hex[byte >> 4];
        result += hex[byte & 15];
    }
    return result;
}

}
