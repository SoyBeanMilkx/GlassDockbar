#include "EffectProcess.h"
#include "ReadySignal.h"
#include "diag/Format.h"
#include "diag/Log.h"
#include "diag/Span.h"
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

void RunEffectProcess(const std::filesystem::path& executable, EffectCommand action, HWND owner,
                      bool elevated) {
    diag::Activity activity;
    diag::Span span("gui", "controller.command");
    auto failure = [&](DWORD code, std::string detail) {
        span.End(HRESULT_FROM_WIN32(code));
        return ProcessError(code, std::move(detail));
    };
    const wchar_t* option = action == EffectCommand::Enable    ? L"--enable"
                            : action == EffectCommand::Disable ? L"--disable"
                                                               : L"--update-modules";
    bool enable = action == EffectCommand::Enable;
    auto directory = executable.parent_path();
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
        if (!output)
            throw failure(GetLastError(), "Cannot open controller output log");
        input.Reset(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!input)
            throw failure(GetLastError(), "Cannot open controller input");
    }
    auto parameters = std::wstring(option) + L" --diag-parent=" + std::to_wstring(diag::Current().operation);
    auto command = L"\"" + executable.wstring() + L"\" " + parameters;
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
        launch.lpParameters = parameters.c_str();
        launch.lpDirectory = directory.c_str();
        launch.nShow = SW_HIDE;
        BOOL started = ShellExecuteExW(&launch);
        DWORD error = started ? ERROR_SUCCESS : GetLastError();
        if (SUCCEEDED(apartment))
            CoUninitialize();
        if (!started || !launch.hProcess)
            throw failure(error ? error : ERROR_INVALID_HANDLE, "Cannot start elevated module update");
        process.hProcess = launch.hProcess;
    } else if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                               nullptr, directory.c_str(), &startup, &process)) {
        throw failure(GetLastError(), "Cannot start effects controller");
    }
    Handle worker(process.hProcess), thread(process.hThread);
    diag::Write(diag::Level::Info, "gui", "controller.spawn", {},
                L"target_pid=" + std::to_wstring(GetProcessId(worker.Get())) + L" command=" + option +
                    L" image=" + executable.filename().wstring());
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
            diag::Write(diag::Level::Error, "gui", "controller.exit", diag::Code::Exit(code));
            throw failure(code ? code : ERROR_PROCESS_ABORTED,
                          (details.empty() ? "Effects controller exited before completion" : details) +
                              "\nExit code: " + diag::Hex(code));
        }
        if (wait == WAIT_FAILED || GetTickCount64() >= deadline) {
            auto error = wait == WAIT_FAILED ? GetLastError() : ERROR_TIMEOUT;
            // Request an orderly stop if startup never became ready.
            if (enable) {
                Handle stop(OpenEventW(EVENT_MODIFY_STATE, FALSE, SessionObjectName(L"Stop").c_str()));
                if (stop)
                    SetEvent(stop.Get());
            }
            throw failure(error, update
                                     ? "Module update timed out; see gui-update.log and module logs"
                                     : "Effects controller timed out; see gui-enable.log / gui-disable.log");
        }
    }
}

} // namespace glass
