#include "ModuleFile.h"
#include "BundleResources.h"
#include "app/diag/Service.h"
#include "diag/Log.h"
#include "utils/AppContainer.h"
#include "utils/Compression.h"
#include "utils/FileHash.h"
#include "utils/Handle.h"
#include <aclapi.h>
#include <restartmanager.h>
#include <sddl.h>

namespace glass {
namespace {

HRESULT UpdateFailure(const std::filesystem::path& path, HRESULT result) {
    Log(L"Cannot replace module " + path.wstring(), result);
    if (result != E_ACCESSDENIED && result != HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION))
        return result;

    DWORD session = 0;
    wchar_t key[CCH_RM_SESSION_KEY + 1]{};
    if (RmStartSession(&session, 0, key) != ERROR_SUCCESS)
        return result;
    struct Session {
        DWORD handle;
        ~Session() {
            RmEndSession(handle);
        }
    } cleanup{session};
    const wchar_t* filename = path.c_str();
    if (RmRegisterResources(session, 1, &filename, 0, nullptr, 0, nullptr) != ERROR_SUCCESS)
        return result;
    UINT needed = 0, count = 0;
    DWORD reasons = 0;
    DWORD status = RmGetList(session, &needed, &count, nullptr, &reasons);
    if (status != ERROR_MORE_DATA || !needed || needed > 1024)
        return result;
    std::vector<RM_PROCESS_INFO> users(needed);
    count = needed;
    if (RmGetList(session, &needed, &count, users.data(), &reasons) != ERROR_SUCCESS || !count)
        return result;
    for (UINT index = 0; index < count; ++index)
        Log(L"Module is in use (PID " + std::to_wstring(users[index].Process.dwProcessId) + L")");
    return HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION);
}

HRESULT WriteBytes(const wchar_t* path, std::span<const BYTE> bytes) {
    Handle output(
        CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!output)
        return HRESULT_FROM_WIN32(GetLastError());
    DWORD written = 0;
    if (!WriteFile(output.Get(), bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr))
        return HRESULT_FROM_WIN32(GetLastError());
    if (written != bytes.size())
        return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
    return FlushFileBuffers(output.Get()) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

template <class Write> HRESULT Publish(const std::filesystem::path& target, Write write) {
    wchar_t temporary[MAX_PATH]{};
    if (!GetTempFileNameW(target.parent_path().c_str(), L"gdb", 0, temporary))
        return HRESULT_FROM_WIN32(GetLastError());
    HRESULT hr = write(temporary);
    if (SUCCEEDED(hr) &&
        !MoveFileExW(temporary, target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        hr = HRESULT_FROM_WIN32(GetLastError());
    DeleteFileW(temporary);
    return hr;
}

struct DirectoryLock {
    Handle mutex;
    ~DirectoryLock() {
        if (mutex)
            ReleaseMutex(mutex.Get());
    }
    HRESULT Acquire(const std::filesystem::path& directory) {
        auto path = directory.wstring();
        FileDigest digest{};
        HRESULT hr =
            HashBytes({reinterpret_cast<const BYTE*>(path.data()), path.size() * sizeof(wchar_t)}, digest);
        if (FAILED(hr))
            return hr;
        auto name = L"Local\\GlassDockbar.Modules." + DigestText(digest);
        Handle pending(CreateMutexW(nullptr, FALSE, name.c_str()));
        if (!pending)
            return HRESULT_FROM_WIN32(GetLastError());
        DWORD wait = WaitForSingleObject(pending.Get(), 30000);
        if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED)
            return HRESULT_FROM_WIN32(wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError());
        mutex = std::move(pending);
        return S_OK;
    }
};

struct ModuleSource {
    Handle file;
    std::span<const BYTE> packed;

    HRESULT Open(const std::filesystem::path& path) {
        auto filename = path.filename().wstring();
        int id = 0;
        for (const auto& module : BundledModules) {
            if (_wcsicmp(filename.c_str(), module.name) == 0)
                id = module.resource;
        }
        HRSRC resource = id ? FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA) : nullptr;
        if (resource) {
            HGLOBAL loaded = LoadResource(nullptr, resource);
            auto* data = static_cast<const BYTE*>(loaded ? LockResource(loaded) : nullptr);
            DWORD size = SizeofResource(nullptr, resource);
            if (!data || !size)
                return HRESULT_FROM_WIN32(ERROR_RESOURCE_DATA_NOT_FOUND);
            packed = {data, size};
            return S_OK;
        }
        file.Reset(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                               FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
        return file ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    }

    HRESULT Digest(FileDigest& digest) const {
        return packed.empty() ? HashOpenFile(file.Get(), digest) : PackedDataDigest(packed, digest);
    }

    HRESULT Copy(const std::filesystem::path& path, const wchar_t* temporary) const {
        if (packed.empty())
            return CopyFileW(path.c_str(), temporary, FALSE) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
        std::vector<BYTE> unpacked;
        HRESULT hr = UnpackData(packed, unpacked);
        if (FAILED(hr))
            return hr;
        return WriteBytes(temporary, unpacked);
    }
};

HRESULT SaveHashes(const std::filesystem::path& directory) {
    std::string text;
    for (const auto& module : BundledModules) {
        FileDigest digest{};
        HRESULT hr = HashFile(directory / module.name, digest);
        if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
            continue;
        if (FAILED(hr))
            return hr;
        auto hex = DigestText(digest);
        std::wstring_view name(module.name);
        text += std::string(hex.begin(), hex.end()) + "  " + std::string(name.begin(), name.end()) + "\n";
    }
    auto manifest = directory / L"hashes.txt";
    std::span bytes(reinterpret_cast<const BYTE*>(text.data()), text.size());
    FileDigest current{}, expected{};
    if (SUCCEEDED(HashFile(manifest, current)) && SUCCEEDED(HashBytes(bytes, expected)) &&
        current == expected)
        return S_OK;
    return Publish(manifest, [&](const wchar_t* temporary) { return WriteBytes(temporary, bytes); });
}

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

HRESULT RefreshModuleHashes(const std::filesystem::path& directory) {
    DirectoryLock lock;
    HRESULT hr = lock.Acquire(directory);
    return FAILED(hr) ? hr : SaveHashes(directory);
}

HRESULT ModuleFileDigest(const std::filesystem::path& source, FileDigest& digest) {
    ModuleSource input;
    HRESULT hr = input.Open(source);
    return FAILED(hr) ? hr : input.Digest(digest);
}

HRESULT PrepareModuleFile(DWORD processId, const std::filesystem::path& source,
                          std::filesystem::path& target) {
    HRESULT logging = diag::PrepareHost(processId);
    if (FAILED(logging))
        diag::Write(diag::Level::Warning, "module", "log.access", diag::Code::HResult(logging));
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
    std::error_code error;
    auto base = std::filesystem::absolute(source, error).parent_path() / L"lib";
    if (error)
        return HRESULT_FROM_WIN32(error.value());
    std::filesystem::create_directories(base, error);
    if (error)
        return HRESULT_FROM_WIN32(error.value());
    DirectoryLock lock;
    hr = lock.Acquire(base);
    if (FAILED(hr))
        return hr;
    target = base / source.filename();
    FileDigest cached{};
    hr = HashFile(target, cached);
    if (FAILED(hr) || cached != digest) {
        hr = Publish(target, [&](const wchar_t* temporary) {
            HRESULT copied = input.Copy(source, temporary);
            if (FAILED(copied))
                return copied;
            FileDigest actual{};
            copied = HashFile(temporary, actual);
            if (FAILED(copied))
                return copied;
            return actual == digest ? S_OK : HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT);
        });
        if (FAILED(hr))
            return UpdateFailure(target, hr);
    }
    if (!sid.empty()) {
        hr = AllowRead(base, sid);
        if (SUCCEEDED(hr))
            hr = AllowRead(target, sid);
        if (FAILED(hr))
            return hr;
    }
    return SaveHashes(base);
}

}
