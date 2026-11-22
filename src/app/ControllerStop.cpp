#include "ControllerStop.h"
#include <algorithm>

namespace glass {
namespace {
HRESULT ProcessExit(HANDLE process, DWORD timeout, HRESULT& result) {
    DWORD wait = WaitForSingleObject(process, timeout);
    if (wait != WAIT_OBJECT_0)
        return HRESULT_FROM_WIN32(wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError());
    DWORD code;
    if (!GetExitCodeProcess(process, &code))
        return HRESULT_FROM_WIN32(GetLastError());
    result = HRESULT_FROM_WIN32(static_cast<HRESULT>(code));
    return S_OK;
}

HRESULT OpenOwner(const std::wstring& scope, Handle& process) {
    Handle owner(OpenFileMappingW(FILE_MAP_READ, FALSE, (scope + L"Stop.Owner").c_str()));
    if (!owner) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND ? S_FALSE : HRESULT_FROM_WIN32(error);
    }
    auto view = static_cast<const DWORD*>(MapViewOfFile(owner.Get(), FILE_MAP_READ, 0, 0, sizeof(DWORD)));
    if (!view)
        return HRESULT_FROM_WIN32(GetLastError());
    DWORD pid = *view;
    UnmapViewOfFile(view);
    process.Reset(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    return process ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

DWORD Remaining(ULONGLONG deadline) {
    auto now = GetTickCount64();
    return now < deadline ? static_cast<DWORD>(deadline - now) : 0;
}
}

HRESULT ControllerStop::Publish(const std::wstring& scope) {
    m_owner.Reset(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(DWORD),
                                     (scope + L"Stop.Owner").c_str()));
    if (!m_owner)
        return HRESULT_FROM_WIN32(GetLastError());
    auto pid = static_cast<DWORD*>(MapViewOfFile(m_owner.Get(), FILE_MAP_WRITE, 0, 0, sizeof(DWORD)));
    if (!pid)
        return HRESULT_FROM_WIN32(GetLastError());
    *pid = GetCurrentProcessId();
    UnmapViewOfFile(pid);
    m_event.Reset(CreateEventW(nullptr, TRUE, FALSE, (scope + L"Stop").c_str()));
    return m_event ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

HRESULT ControllerStop::Request(const std::wstring& scope, HRESULT& controllerResult, DWORD timeout) {
    controllerResult = S_OK;
    auto deadline = GetTickCount64() + timeout;
    auto instanceName = scope + L"App";
    bool signaledLegacy = false;
    for (;;) {
        Handle instance(OpenMutexW(SYNCHRONIZE, FALSE, instanceName.c_str()));
        if (!instance) {
            DWORD error = GetLastError();
            return error == ERROR_FILE_NOT_FOUND ? S_OK : HRESULT_FROM_WIN32(error);
        }
        if (!signaledLegacy) {
            Handle event(OpenEventW(EVENT_MODIFY_STATE, FALSE, (scope + L"Stop").c_str()));
            if (event) {
                Handle process;
                HRESULT hr = OpenOwner(scope, process);
                if (FAILED(hr))
                    return hr;
                if (!SetEvent(event.Get()))
                    return HRESULT_FROM_WIN32(GetLastError());
                if (process)
                    return ProcessExit(process.Get(), Remaining(deadline), controllerResult);
                signaledLegacy = true;
            } else if (GetLastError() != ERROR_FILE_NOT_FOUND) {
                return HRESULT_FROM_WIN32(GetLastError());
            }
        }
        instance.Reset();
        DWORD remaining = Remaining(deadline);
        if (!remaining)
            return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        Sleep(std::min<DWORD>(50, remaining));
    }
}
}
