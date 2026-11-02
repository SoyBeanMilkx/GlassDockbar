#include "EffectController.h"
#include "app/ExplorerSession.h"
#include "utils/Handle.h"
#include "utils/Logging.h"
#include <stdexcept>
#include <system_error>

namespace glass::gui {
namespace {

std::filesystem::path LogDirectory() {
    wchar_t directory[32768]{};
    DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", directory, std::size(directory));
    auto path = size && size < std::size(directory) ? std::filesystem::path(directory)
                                                    : std::filesystem::temp_directory_path();
    path /= L"GlassDockbar";
    std::filesystem::create_directories(path);
    return path;
}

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

void Command(const std::filesystem::path& directory, const std::filesystem::path& logs, bool enable) {
    auto log = (logs.empty() ? LogDirectory() : logs) / (enable ? L"gui-enable.log" : L"gui-disable.log");
    SECURITY_ATTRIBUTES attributes{sizeof(attributes), nullptr, TRUE};
    Handle output(CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    Handle input(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!output || !input)
        throw std::runtime_error("Cannot open controller log");
    auto executable = directory / L"GlassDockbar.exe";
    auto command = L"\"" + executable.wstring() + (enable ? L"\" --enable" : L"\" --disable");
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = input.Get();
    startup.hStdOutput = startup.hStdError = output.Get();
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                        directory.c_str(), &startup, &process))
        throw std::system_error(GetLastError(), std::system_category(), "Start effects controller");
    Handle worker(process.hProcess), thread(process.hThread);
    ULONGLONG deadline = GetTickCount64() + (enable ? 30000 : 90000);
    for (;;) {
        DWORD wait = WaitForSingleObject(worker.Get(), 100);
        if (enable && wait == WAIT_TIMEOUT && ReadOutput(log).find("Ready.") != std::string::npos)
            return;
        if (wait == WAIT_OBJECT_0) {
            DWORD code = 1;
            GetExitCodeProcess(worker.Get(), &code);
            if (!enable && code == 0)
                return;
            auto details = ReadOutput(log);
            Log(L"Settings controller command failed", E_FAIL);
            throw std::runtime_error(details.empty() ? "Effects controller exited before completion"
                                                     : details);
        }
        if (wait == WAIT_FAILED || GetTickCount64() >= deadline) {
            // Request an orderly stop if startup never became ready.
            if (enable) {
                Handle stop(OpenEventW(EVENT_MODIFY_STATE, FALSE, SessionObjectName(L"Stop").c_str()));
                if (stop)
                    SetEvent(stop.Get());
            }
            throw std::runtime_error("Effects controller timed out; see gui-enable.log / gui-disable.log");
        }
    }
}

std::wstring Widen(const char* text) {
    int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    std::wstring value(length ? length : 1, L'\0');
    if (length)
        MultiByteToWideChar(CP_UTF8, 0, text, -1, value.data(), length);
    value.pop_back();
    return value;
}

}

EffectController::EffectController(std::filesystem::path directory, std::filesystem::path logs)
    : m_directory(std::move(directory)), m_logs(std::move(logs)) {}

EffectController::~EffectController() {
    if (m_worker.joinable())
        m_worker.join();
}

bool EffectController::IsRunning() {
    Handle instance(OpenMutexW(SYNCHRONIZE, FALSE, SessionObjectName(L"App").c_str()));
    return static_cast<bool>(instance);
}

bool EffectController::Busy() const {
    return m_worker.joinable();
}

void EffectController::Begin(Action action) {
    if (Busy())
        return;
    m_worker = std::thread([this, action] {
        Result result{true, action == Action::Apply ? L"配置已保存，效果已启用。"
                                                    : L"效果已停用，系统外观已恢复。"};
        try {
            Command(m_directory, m_logs, false);
            if (action == Action::Apply)
                Command(m_directory, m_logs, true);
        } catch (const std::exception& error) {
            result = {false, L"操作未完成：\n" + Widen(error.what())};
        } catch (...) {
            result = {false, L"操作未完成，请查看日志后重试。"};
        }
        std::lock_guard lock(m_mutex);
        m_result = std::move(result);
    });
}

std::optional<EffectController::Result> EffectController::Poll() {
    std::optional<Result> result;
    {
        std::lock_guard lock(m_mutex);
        result = std::move(m_result);
        m_result.reset();
    }
    if (result)
        m_worker.join();
    return result;
}

}
