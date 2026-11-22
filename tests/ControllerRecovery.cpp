#include "app/ControllerStop.h"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

using namespace glass;
namespace {
void Require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

std::wstring Scope(DWORD id) {
    return L"Local\\GlassDockbar.Tests." + std::to_wstring(id) + L".";
}

int Worker(const std::wstring& scope, int code, bool legacy) {
    Handle instance(CreateMutexW(nullptr, FALSE, (scope + L"App").c_str()));
    ControllerStop stop;
    Handle ready(OpenEventW(EVENT_MODIFY_STATE, FALSE, (scope + L"TestReady").c_str()));
    Handle event;
    if (legacy)
        event.Reset(CreateEventW(nullptr, TRUE, FALSE, (scope + L"Stop").c_str()));
    else
        Require(stop.Publish(scope) == S_OK, "publish stop endpoint");
    auto signal = legacy ? event.Get() : stop.Event();
    Require(instance && ready && signal, "private controller ready");
    SetEvent(ready.Get());
    Require(WaitForSingleObject(signal, 4000) == WAIT_OBJECT_0, "receive stop request");
    Sleep(400);
    return code;
}

void CheckExit(int code, bool legacy = false) {
    DWORD id = GetCurrentProcessId();
    auto scope = Scope(id);
    Handle ready(CreateEventW(nullptr, TRUE, FALSE, (scope + L"TestReady").c_str()));
    wchar_t exe[32768]{};
    Require(ready && GetModuleFileNameW(nullptr, exe, std::size(exe)), "prepare worker");
    auto command = L"\"" + std::wstring(exe) + L"\" " + std::to_wstring(id) + L" " + std::to_wstring(code);
    if (legacy)
        command += L" --legacy";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    Require(CreateProcessW(exe, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr,
                           &startup, &child),
            "start private worker");
    Handle process(child.hProcess), thread(child.hThread);
    Require(WaitForSingleObject(ready.Get(), 3000) == WAIT_OBJECT_0, "worker published");
    HRESULT result = S_OK;
    Require(ControllerStop::Request(scope, result, 20) == HRESULT_FROM_WIN32(ERROR_TIMEOUT), "stop timeout");
    Require(ControllerStop::Request(scope, result, 3000) == S_OK && result == HRESULT_FROM_WIN32(code),
            "read actual worker exit on retry");
    Require(ControllerStop::Request(scope, result) == S_OK && result == S_OK, "stop again after completion");
}
}

int main(int argc, char** argv) {
    try {
        if (argc >= 3)
            return Worker(Scope(std::strtoul(argv[1], nullptr, 10)), std::atoi(argv[2]), argc == 4);
        CheckExit(ERROR_ACCESS_DENIED);
        CheckExit(ERROR_TIMEOUT);
        CheckExit(static_cast<int>(E_FAIL));
        CheckExit(0);
        CheckExit(0, true);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
