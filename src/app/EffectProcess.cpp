#include "EffectProcess.h"
#include "ReadySignal.h"
#include "utils/Logging.h"
#include <objbase.h>
#include <shellapi.h>
#include <stdexcept>
#include <system_error>
namespace glass {
namespace {
std::string ReadOutput(const std::filesystem::path& path) {
    Handle file(CreateFileW(path.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file)
        return {};
    char buffer[16384]{};
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file.Get(), &size) && size.QuadPart > static_cast<LONGLONG>(sizeof(buffer))) {
        size.QuadPart -= sizeof(buffer);
        SetFilePointerEx(file.Get(), size, nullptr, FILE_BEGIN);
    }
    DWORD count = 0;
    if (!ReadFile(file.Get(), buffer, sizeof(buffer), &count, nullptr))
        return {};
    return {buffer, count};
}

} // namespace
EffectState ReadEffectState() {
    if (ReadySignal::IsReady())
        return EffectState::Ready;
    Handle controller(OpenMutexW(SYNCHRONIZE, FALSE, SessionObjectName(L"App").c_str()));
    return controller ? EffectState::Pending : EffectState::Stopped;
}

void RunEffectProcess(const std::filesystem::path& directory, EffectCommand action, HWND owner,
                      bool elevated) {
    const wchar_t* option = action == EffectCommand::Enable    ? L"--enable"
                            : action == EffectCommand::Disable ? L"--disable"
                                                               : L"--update-modules";
    bool enable = action == EffectCommand::Enable;
    auto log = directory / L"logs" /
               (enable                             ? L"gui-enable.log"
                : action == EffectCommand::Disable ? L"gui-disable.log"
                                                   : L"gui-update.log");
    SECURITY_ATTRIBUTES attributes{sizeof(attributes), nullptr, TRUE};
    Handle output, input;
    if (!elevated) {
        std::filesystem::create_directories(log.parent_path());
        output.Reset(CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes,
                                 CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        input.Reset(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!output || !input)
            throw std::system_error(GetLastError(), std::system_category(), "Open controller log");
    }
    auto executable = directory / L"GlassDockbar.exe";
    auto command = L"\"" + executable.wstring() + L"\" " + option;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = input.Get();
    startup.hStdOutput = startup.hStdError = output.Get();
    PROCESS_INFORMATION process{};
    if (elevated) {
        HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        SHELLEXECUTEINFOW launch{};
        launch.cbSize = sizeof(launch);
        launch.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
        launch.hwnd = owner;
        launch.lpVerb = L"runas";
        launch.lpFile = executable.c_str();
        launch.lpParameters = option;
        launch.lpDirectory = directory.c_str();
        launch.nShow = SW_HIDE;
        BOOL started = ShellExecuteExW(&launch);
        DWORD error = started ? ERROR_SUCCESS : GetLastError();
        if (SUCCEEDED(apartment))
            CoUninitialize();
        if (!started || !launch.hProcess)
            throw std::system_error(error ? error : ERROR_INVALID_HANDLE, std::system_category(),
                                    "Start elevated module update");
        process.hProcess = launch.hProcess;
    } else if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                               nullptr, directory.c_str(), &startup, &process)) {
        throw std::system_error(GetLastError(), std::system_category(), "Start effects controller");
    }
    Handle worker(process.hProcess), thread(process.hThread);
    bool update = action == EffectCommand::Update;
    ULONGLONG deadline = GetTickCount64() + (enable ? 30000 : update ? 180000 : 90000);
    for (;;) {
        DWORD wait = WaitForSingleObject(worker.Get(), 100);
        if (enable && wait == WAIT_TIMEOUT && ReadySignal::IsReady(process.dwProcessId))
            return;
        if (wait == WAIT_OBJECT_0) {
            DWORD code = 1;
            GetExitCodeProcess(worker.Get(), &code);
            if (!enable && code == 0)
                return;
            auto details = elevated ? std::string{} : ReadOutput(log);
            Log(L"Settings controller command failed", E_FAIL);
            throw std::system_error(code ? code : ERROR_PROCESS_ABORTED, std::system_category(),
                                    details.empty() ? "Effects controller exited before completion"
                                                    : details);
        }
        if (wait == WAIT_FAILED || GetTickCount64() >= deadline) {
            // Request an orderly stop if startup never became ready.
            if (enable) {
                Handle stop(OpenEventW(EVENT_MODIFY_STATE, FALSE, SessionObjectName(L"Stop").c_str()));
                if (stop)
                    SetEvent(stop.Get());
            }
            throw std::runtime_error(
                update ? "Module update timed out; see gui-update.log and module logs"
                       : "Effects controller timed out; see gui-enable.log / gui-disable.log");
        }
    }
}

} // namespace glass
