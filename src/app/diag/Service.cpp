#include "Service.h"
#include "diag/Control.h"
#include "diag/Log.h"
#include "diag/LogStore.h"
#include "utils/AppContainer.h"
#include <aclapi.h>
#include <sddl.h>

namespace glass::diag {
namespace {

HRESULT Grant(const std::filesystem::path& path, const std::wstring& sid, DWORD rights, bool inherit) {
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
    access.grfAccessPermissions = rights;
    access.grfAccessMode = GRANT_ACCESS;
    access.grfInheritance = inherit ? SUB_CONTAINERS_AND_OBJECTS_INHERIT : NO_INHERITANCE;
    access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    access.Trustee.ptstrName = static_cast<wchar_t*>(principal);
    result = SetEntriesInAclW(1, &access, previous, &updated);
    if (result == ERROR_SUCCESS)
        result = SetNamedSecurityInfoW(const_cast<wchar_t*>(path.c_str()), SE_FILE_OBJECT,
                                       DACL_SECURITY_INFORMATION, nullptr, nullptr, updated, nullptr);
    LocalFree(updated);
    LocalFree(principal);
    LocalFree(descriptor);
    return HRESULT_FROM_WIN32(result);
}

HRESULT LowIntegrity(const std::filesystem::path& path) {
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"S:(ML;OICI;NW;;;LW)", SDDL_REVISION_1,
                                                              &descriptor, nullptr))
        return HRESULT_FROM_WIN32(GetLastError());
    PACL label = nullptr;
    BOOL present = FALSE, defaulted = FALSE;
    GetSecurityDescriptorSacl(descriptor, &present, &label, &defaulted);
    DWORD result = SetNamedSecurityInfoW(const_cast<wchar_t*>(path.c_str()), SE_FILE_OBJECT,
                                         LABEL_SECURITY_INFORMATION, nullptr, nullptr, nullptr, label);
    LocalFree(descriptor);
    return HRESULT_FROM_WIN32(result);
}

}

HRESULT PrepareHost(DWORD process) noexcept {
    try {
        auto directory = Directory();
        std::filesystem::create_directories(HostDirectory(process));
        Control control;
        if (!control.Open(true))
            return HRESULT_FROM_WIN32(ERROR_OPEN_FAILED);
        std::wstring sid;
        HRESULT hr = AppContainerSid(process, sid);
        if (FAILED(hr) || sid.empty())
            return hr;
        for (const auto& path : {directory.parent_path(), directory}) {
            hr = Grant(path, sid, FILE_GENERIC_READ | FILE_GENERIC_EXECUTE, false);
            if (FAILED(hr))
                return hr;
        }
        hr = Grant(directory / L"control.bin", sid, FILE_GENERIC_READ, false);
        if (SUCCEEDED(hr))
            hr = Grant(HostDirectory(process), sid,
                       FILE_GENERIC_READ | FILE_GENERIC_WRITE | FILE_GENERIC_EXECUTE | DELETE, true);
        if (SUCCEEDED(hr))
            hr = LowIntegrity(HostDirectory(process));
        return hr;
    } catch (const std::filesystem::filesystem_error& error) {
        return HRESULT_FROM_WIN32(error.code().value());
    } catch (...) {
        return E_FAIL;
    }
}

void InitializeService() noexcept {
    auto hr = PrepareHost(GetCurrentProcessId());
    Start();
    if (FAILED(hr))
        Write(Level::Warning, "diag", "storage.prepare", Code::HResult(hr));
    try {
        LogStore::Prune(Directory());
    } catch (...) {
    }
}

HRESULT DetailedMode(bool enabled) noexcept {
    Control control;
    bool changed = control.SetDetailed(enabled);
    if (changed)
        Write(Level::Info, "diag", enabled ? "detail.begin" : "detail.end", {},
              enabled ? L"duration_seconds=300" : L"");
    return changed ? S_OK : HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
}

bool DetailedMode() noexcept {
    return Enabled(Level::Trace);
}

}
