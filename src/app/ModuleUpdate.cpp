#include "ModuleUpdate.h"
#include "BundleResources.h"
#include "LoadedModules.h"
#include "ModuleFile.h"
#include "diag/Log.h"
#include "utils/Handle.h"
#include <restartmanager.h>
#include <vector>

namespace glass {
namespace {
class RestartSession {
public:
    ~RestartSession() {
        if (m_open) {
            Restart();
            RmEndSession(m_session);
        }
    }
    HRESULT Open() {
        wchar_t key[CCH_RM_SESSION_KEY + 1]{};
        DWORD result = RmStartSession(&m_session, 0, key);
        m_open = result == ERROR_SUCCESS;
        return HRESULT_FROM_WIN32(result);
    }
    HRESULT Resources(const std::vector<std::filesystem::path>& paths,
                      std::vector<RM_UNIQUE_PROCESS>& hosts) {
        std::vector<const wchar_t*> names;
        for (auto& path : paths)
            names.push_back(path.c_str());
        return HRESULT_FROM_WIN32(RmRegisterResources(
            m_session, static_cast<UINT>(names.size()), names.empty() ? nullptr : names.data(),
            static_cast<UINT>(hosts.size()), hosts.empty() ? nullptr : hosts.data(), 0, nullptr));
    }
    HRESULT Users(std::vector<RM_PROCESS_INFO>& users) const {
        users.clear();
        for (unsigned attempt = 0; attempt < 8; ++attempt) {
            UINT needed = 0, count = static_cast<UINT>(users.size());
            DWORD reasons = 0;
            DWORD result =
                RmGetList(m_session, &needed, &count, users.empty() ? nullptr : users.data(), &reasons);
            if (result == ERROR_SUCCESS) {
                users.resize(count);
                return S_OK;
            }
            if (result != ERROR_MORE_DATA || needed > 4096)
                return HRESULT_FROM_WIN32(result);
            users.resize(needed);
        }
        return HRESULT_FROM_WIN32(ERROR_RETRY);
    }
    HRESULT Processes(const std::vector<RM_PROCESS_INFO>& users) {
        std::vector<RM_UNIQUE_PROCESS> processes;
        DWORD ownSession = 0;
        if (!ProcessIdToSessionId(GetCurrentProcessId(), &ownSession))
            return HRESULT_FROM_WIN32(GetLastError());
        for (const auto& user : users) {
            if (user.Process.dwProcessId == GetCurrentProcessId() || user.ApplicationType == RmService ||
                user.TSSessionId != ownSession)
                return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
            Handle process(OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE,
                                       FALSE, user.Process.dwProcessId));
            if (!process) {
                DWORD error = GetLastError();
                if (error == ERROR_INVALID_PARAMETER)
                    continue;
                return HRESULT_FROM_WIN32(error);
            }
            if (WaitForSingleObject(process.Get(), 0) == WAIT_OBJECT_0)
                continue;
            FILETIME started{}, exited{}, kernel{}, cpu{};
            BOOL critical = FALSE;
            if (!GetProcessTimes(process.Get(), &started, &exited, &kernel, &cpu) ||
                !IsProcessCritical(process.Get(), &critical))
                return HRESULT_FROM_WIN32(GetLastError());
            if (CompareFileTime(&started, &user.Process.ProcessStartTime))
                continue;
            if (critical || user.ApplicationType == RmCritical)
                return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
            processes.push_back(user.Process);
        }
        m_registered = !processes.empty();
        if (!m_registered)
            return S_OK;
        return HRESULT_FROM_WIN32(RmRegisterResources(
            m_session, 0, nullptr, static_cast<UINT>(processes.size()), processes.data(), 0, nullptr));
    }
    HRESULT Shutdown() {
        if (!m_registered)
            return S_OK;
        m_shutdown = true;
        DWORD result = RmShutdown(m_session, RmForceShutdown, nullptr);
        if (result == ERROR_FAIL_NOACTION_REBOOT || result == ERROR_FAIL_SHUTDOWN) {
            UINT needed = 0, count = 0;
            DWORD reasons = 0;
            RmGetList(m_session, &needed, &count, nullptr, &reasons);
            if (reasons & RmRebootReasonPermissionDenied)
                result = ERROR_ACCESS_DENIED;
        }
        return HRESULT_FROM_WIN32(result);
    }
    HRESULT Restart() {
        if (!m_shutdown)
            return S_OK;
        m_shutdown = false;
        HRESULT result = HRESULT_FROM_WIN32(RmRestart(m_session, 0, nullptr));
        Log(L"Restart module users", result);
        return result;
    }

private:
    DWORD m_session = 0;
    bool m_open = false, m_shutdown = false, m_registered = false;
};

struct ModuleUpdatePlan {
    std::vector<std::filesystem::path> sources;
    std::vector<RM_PROCESS_INFO> users;

    HRESULT Inspect(const std::filesystem::path& directory) {
        std::vector<std::filesystem::path> replaced;
        ModuleDigests expected{};
        for (size_t i = 0; i < expected.size(); ++i) {
            const auto& module = BundledModules[i];
            auto source = directory / module.name;
            auto target = directory / L"lib" / module.name;
            FileDigest installed{};
            HRESULT hr = ModuleFileDigest(source, expected[i]);
            if (FAILED(hr))
                return hr;
            hr = HashFile(target, installed);
            if (SUCCEEDED(hr)) {
                if (installed == expected[i])
                    continue;
                replaced.push_back(target);
            } else if (hr != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) &&
                       hr != HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)) {
                return hr;
            }
            sources.push_back(source);
        }
        std::vector<RM_UNIQUE_PROCESS> hosts;
        HRESULT hr = FindOutdatedModuleHosts(expected, hosts);
        if (FAILED(hr) || (replaced.empty() && hosts.empty()))
            return hr;
        RestartSession session;
        hr = session.Open();
        if (SUCCEEDED(hr))
            hr = session.Resources(replaced, hosts);
        return FAILED(hr) ? hr : session.Users(users);
    }
};
}

HRESULT DescribeModuleUsers(const std::filesystem::path& directory, std::wstring& description) {
    description.clear();
    ModuleUpdatePlan plan;
    HRESULT result = plan.Inspect(directory);
    if (SUCCEEDED(result))
        for (const auto& user : plan.users)
            description += std::wstring(user.strAppName) + L" (PID " +
                           std::to_wstring(user.Process.dwProcessId) + L")\n";
    return result;
}

HRESULT UpdateModules(const std::filesystem::path& directory) {
    ModuleUpdatePlan plan;
    HRESULT result = plan.Inspect(directory);
    if (FAILED(result))
        return result;
    if (plan.users.empty() && plan.sources.empty())
        return RefreshModuleHashes(directory / L"lib");
    RestartSession session;
    if (!plan.users.empty()) {
        for (const auto& user : plan.users)
            Log(L"Update requires restart (PID " + std::to_wstring(user.Process.dwProcessId) + L")");
        result = session.Open();
        if (SUCCEEDED(result))
            result = session.Processes(plan.users);
        if (SUCCEEDED(result))
            result = session.Shutdown();
        if (FAILED(result)) {
            Log(L"Cannot stop module users", result);
            return result;
        }
    }
    for (const auto& source : plan.sources) {
        std::filesystem::path target;
        result = PrepareModuleFile(GetCurrentProcessId(), source, target);
        Log(L"Update module " + source.filename().wstring(), result);
        if (FAILED(result))
            break;
    }
    HRESULT restarted = session.Restart();
    if (FAILED(result) || FAILED(restarted))
        return FAILED(result) ? result : restarted;
    ModuleUpdatePlan remaining;
    result = remaining.Inspect(directory);
    if (FAILED(result))
        return result;
    if (!remaining.sources.empty() || !remaining.users.empty()) {
        for (const auto& user : remaining.users)
            Log(L"Module update still pending (PID " + std::to_wstring(user.Process.dwProcessId) + L")");
        return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    }
    return RefreshModuleHashes(directory / L"lib");
}
}
