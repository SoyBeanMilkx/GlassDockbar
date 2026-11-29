#include "ShellHosts.h"
#include "utils/Handle.h"
#include <algorithm>
#include <filesystem>
#include <tlhelp32.h>

namespace glass {
HRESULT FindShellHosts(std::vector<DWORD>& result, bool includeExplorer) {
    result.clear();
    wchar_t windows[MAX_PATH]{};
    UINT length = GetWindowsDirectoryW(windows, std::size(windows));
    if (!length)
        return HRESULT_FROM_WIN32(GetLastError());
    if (length >= std::size(windows))
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    const std::filesystem::path root(windows);
    std::vector<std::filesystem::path> expected{
        root / L"System32\\ShellHost.exe",
        root / L"SystemApps\\ShellExperienceHost_cw5n1h2txyewy\\ShellExperienceHost.exe",
        root / L"SystemApps\\Microsoft.Windows.StartMenuExperienceHost_"
               L"cw5n1h2txyewy\\StartMenuExperienceHost.exe",
        root / L"SystemApps\\MicrosoftWindows.Client.CBS_cw5n1h2txyewy\\SearchHost.exe"};
    if (includeExplorer)
        expected.push_back(root / L"explorer.exe");
    DWORD session = 0;
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &session))
        return HRESULT_FROM_WIN32(GetLastError());
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!snapshot || !Process32FirstW(snapshot.Get(), &entry))
        return HRESULT_FROM_WIN32(GetLastError());
    do {
        auto target = std::find_if(expected.begin(), expected.end(), [&](const auto& path) {
            return !_wcsicmp(entry.szExeFile, path.filename().c_str());
        });
        DWORD targetSession = 0;
        if (target == expected.end() || !ProcessIdToSessionId(entry.th32ProcessID, &targetSession) ||
            targetSession != session)
            continue;
        Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID));
        wchar_t path[32768]{};
        DWORD size = std::size(path);
        if (!process || !QueryFullProcessImageNameW(process.Get(), 0, path, &size)) {
            DWORD error = GetLastError();
            if (includeExplorer && error != ERROR_INVALID_PARAMETER)
                return HRESULT_FROM_WIN32(error);
            continue;
        }
        if (!_wcsicmp(path, target->c_str()))
            result.push_back(entry.th32ProcessID);
    } while (Process32NextW(snapshot.Get(), &entry));
    DWORD error = GetLastError();
    return error == ERROR_NO_MORE_FILES ? S_OK : HRESULT_FROM_WIN32(error);
}

std::vector<DWORD> ShellHosts() {
    std::vector<DWORD> hosts;
    FindShellHosts(hosts, false);
    return hosts;
}
}
