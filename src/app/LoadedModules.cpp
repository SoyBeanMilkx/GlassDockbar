#include "LoadedModules.h"
#include "ShellHosts.h"
#include "diag/Log.h"
#include "utils/Handle.h"
#include "utils/Pipe.h"
#include <tlhelp32.h>

namespace glass {
namespace {
HRESULT Outdated(DWORD pid, const ModuleDigests& expected) {
    Handle snapshot;
    for (unsigned attempt = 0; attempt < 8; ++attempt) {
        snapshot.Reset(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid));
        if (snapshot || GetLastError() != ERROR_BAD_LENGTH)
            break;
    }
    if (!snapshot)
        return HRESULT_FROM_WIN32(GetLastError());
    MODULEENTRY32W loaded{};
    loaded.dwSize = sizeof(loaded);
    const FileDigest* dock = nullptr;
    for (BOOL more = Module32FirstW(snapshot.Get(), &loaded); more;
         more = Module32NextW(snapshot.Get(), &loaded)) {
        for (size_t i = 0; i < expected.size(); ++i) {
            if (_wcsicmp(loaded.szModule, BundledModules[i].name))
                continue;
            FileDigest actual{};
            HRESULT hr = HashFile(loaded.szExePath, actual);
            if (FAILED(hr) && hr != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) &&
                hr != HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND))
                return hr;
            if (FAILED(hr) || actual != expected[i]) {
                diag::Write(diag::Level::Info, "update", "host.outdated", {},
                            L"target_pid=" + std::to_wstring(pid) + L" module=" + loaded.szModule +
                                L" expected=" + DigestText(expected[i]) + L" loaded_path=" +
                                loaded.szExePath);
                return S_OK;
            }
            if (BundledModules[i].resource == IDR_DOCK_MODULE)
                dock = &expected[i];
        }
    }
    DWORD error = GetLastError();
    if (error != ERROR_NO_MORE_FILES)
        return HRESULT_FROM_WIN32(error);
    if (dock) {
        Response response;
        bool connected = false;
        HRESULT hr = Exchange(pid, Request{}, response, &connected, 750);
        if (SUCCEEDED(hr) && response.moduleDigest != *dock) {
            diag::Write(diag::Level::Info, "update", "host.outdated", {},
                        L"target_pid=" + std::to_wstring(pid) + L" loaded=" +
                            DigestText(response.moduleDigest));
            return S_OK;
        }
        if (connected && hr == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH))
            return S_OK;
    }
    return S_FALSE;
}
}

HRESULT FindOutdatedModuleHosts(const ModuleDigests& expected, std::vector<RM_UNIQUE_PROCESS>& hosts) {
    std::vector<DWORD> candidates;
    HRESULT hr = FindShellHosts(candidates, true);
    if (FAILED(hr))
        return hr;
    for (DWORD pid : candidates) {
        Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid));
        if (!process) {
            DWORD error = GetLastError();
            if (error == ERROR_INVALID_PARAMETER)
                continue;
            return HRESULT_FROM_WIN32(error);
        }
        RM_UNIQUE_PROCESS identity{pid, {}};
        FILETIME exited{}, kernel{}, user{};
        if (!GetProcessTimes(process.Get(), &identity.ProcessStartTime, &exited, &kernel, &user))
            return HRESULT_FROM_WIN32(GetLastError());
        hr = Outdated(pid, expected);
        if (WaitForSingleObject(process.Get(), 0) == WAIT_OBJECT_0)
            continue;
        if (FAILED(hr))
            return hr;
        if (hr == S_OK)
            hosts.push_back(identity);
    }
    return S_OK;
}
}
