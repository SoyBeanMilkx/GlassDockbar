#include "ModuleFile.h"
#include "BundleResources.h"
#include "utils/AppContainer.h"
#include "utils/FileHash.h"
#include "utils/Handle.h"
#include <aclapi.h>
#include <sddl.h>

namespace glass {
namespace {

struct ModuleSource {
    Handle file;
    std::span<const BYTE> bytes;

    HRESULT Open(const std::filesystem::path& path) {
        auto filename = path.filename().wstring();
        int id = _wcsicmp(filename.c_str(), L"GlassDockbar.Hook.dll") == 0    ? IDR_DOCK_MODULE
                 : _wcsicmp(filename.c_str(), L"GlassExplorer.Hook.dll") == 0 ? IDR_EXPLORER_MODULE
                 : _wcsicmp(filename.c_str(), L"GlassMenu.Hook.dll") == 0     ? IDR_MENU_MODULE
                                                                              : 0;
        HRSRC resource = id ? FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA) : nullptr;
        if (resource) {
            HGLOBAL loaded = LoadResource(nullptr, resource);
            auto* data = static_cast<const BYTE*>(loaded ? LockResource(loaded) : nullptr);
            DWORD size = SizeofResource(nullptr, resource);
            if (!data || !size)
                return HRESULT_FROM_WIN32(ERROR_RESOURCE_DATA_NOT_FOUND);
            bytes = {data, size};
            return S_OK;
        }
        file.Reset(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                               FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
        return file ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    }

    HRESULT Digest(FileDigest& digest) const {
        return bytes.empty() ? HashOpenFile(file.Get(), digest) : HashBytes(bytes, digest);
    }

    HRESULT Copy(const std::filesystem::path& path, const wchar_t* temporary) const {
        if (bytes.empty())
            return CopyFileW(path.c_str(), temporary, FALSE) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
        Handle output(
            CreateFileW(temporary, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!output)
            return HRESULT_FROM_WIN32(GetLastError());
        DWORD written = 0;
        if (!WriteFile(output.Get(), bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr))
            return HRESULT_FROM_WIN32(GetLastError());
        if (written != bytes.size())
            return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
        return FlushFileBuffers(output.Get()) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    }
};

HRESULT AllowRead(const std::filesystem::path& path, const std::wstring& sid) {
    PACL previous = nullptr, updated = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    DWORD result = GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr,
                                         nullptr, &previous, nullptr, &descriptor);
    if (result != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(result);
    PSID principal = nullptr;
    if (!ConvertStringSidToSidW(sid.c_str(), &principal)) {
        LocalFree(descriptor);
        return HRESULT_FROM_WIN32(GetLastError());
    }
    EXPLICIT_ACCESSW access{};
    access.grfAccessPermissions = FILE_GENERIC_READ | FILE_GENERIC_EXECUTE;
    access.grfAccessMode = GRANT_ACCESS;
    access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    access.Trustee.ptstrName = static_cast<wchar_t*>(principal);
    result = SetEntriesInAclW(1, &access, previous, &updated);
    if (result == ERROR_SUCCESS)
        result = SetNamedSecurityInfoW(const_cast<wchar_t*>(path.c_str()), SE_FILE_OBJECT,
                                       DACL_SECURITY_INFORMATION, nullptr, nullptr, updated, nullptr);
    LocalFree(updated);
    LocalFree(descriptor);
    LocalFree(principal);
    return HRESULT_FROM_WIN32(result);
}

}

HRESULT ModuleFileDigest(const std::filesystem::path& source, FileDigest& digest) {
    ModuleSource input;
    HRESULT hr = input.Open(source);
    return FAILED(hr) ? hr : input.Digest(digest);
}

HRESULT PrepareModuleFile(DWORD processId, const std::filesystem::path& source,
                          std::filesystem::path& target) {
    target.clear();
    std::wstring sid;
    HRESULT hr = AppContainerSid(processId, sid);
    if (FAILED(hr))
        return hr;
    ModuleSource input;
    hr = input.Open(source);
    if (FAILED(hr))
        return hr;
    FileDigest digest{};
    hr = input.Digest(digest);
    if (FAILED(hr))
        return hr;
    wchar_t directory[32768]{};
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", directory, std::size(directory));
    if (!length || length >= std::size(directory))
        return HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND);
    auto base = std::filesystem::path(directory) / L"GlassDockbar" / L"modules";
    std::error_code error;
    std::filesystem::create_directories(base, error);
    if (error)
        return HRESULT_FROM_WIN32(error.value());
    target = base / (source.stem().wstring() + L"." + DigestText(digest) + source.extension().wstring());
    if (GetFileAttributesW(target.c_str()) == INVALID_FILE_ATTRIBUTES) {
        wchar_t temporary[MAX_PATH]{};
        if (!GetTempFileNameW(base.c_str(), L"dll", 0, temporary))
            return HRESULT_FROM_WIN32(GetLastError());
        hr = input.Copy(source, temporary);
        if (SUCCEEDED(hr) && !MoveFileExW(temporary, target.c_str(), 0)) {
            DWORD failure = GetLastError();
            if (failure != ERROR_ALREADY_EXISTS && failure != ERROR_FILE_EXISTS)
                hr = HRESULT_FROM_WIN32(failure);
        }
        DeleteFileW(temporary);
        if (FAILED(hr))
            return hr;
    }
    FileDigest cached{};
    hr = HashFile(target, cached);
    if (FAILED(hr) || cached != digest)
        return FAILED(hr) ? hr : HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT);
    if (sid.empty())
        return S_OK;
    hr = AllowRead(base, sid);
    return FAILED(hr) ? hr : AllowRead(target, sid);
}

}
