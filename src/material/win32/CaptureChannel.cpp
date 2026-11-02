#include "CaptureChannel.h"
#include "utils/Handle.h"

namespace glass::material::win32 {

std::wstring CapturePipe(DWORD processId, const std::wstring& container) {
    std::wstring prefix = L"\\\\.\\pipe\\LOCAL\\";
    if (!container.empty()) {
        DWORD session = 0;
        ProcessIdToSessionId(processId, &session);
        prefix = L"\\\\.\\pipe\\Sessions\\" + std::to_wstring(session) + L"\\AppContainerNamedObjects\\" +
                 container + L"\\";
    }
    return prefix + L"GlassDockbar.Capture.v1." + std::to_wstring(processId);
}

HRESULT CaptureTransfer(HANDLE pipe, void* buffer, DWORD size, bool write, HANDLE stop, DWORD timeout) {
    Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!event)
        return HRESULT_FROM_WIN32(GetLastError());
    OVERLAPPED operation{};
    operation.hEvent = event.Get();
    DWORD count = 0;
    BOOL done = write ? WriteFile(pipe, buffer, size, &count, &operation)
                      : ReadFile(pipe, buffer, size, &count, &operation);
    if (!done && GetLastError() != ERROR_IO_PENDING)
        return HRESULT_FROM_WIN32(GetLastError());
    ULONGLONG begin = GetTickCount64();
    while (!done) {
        DWORD elapsed = static_cast<DWORD>(GetTickCount64() - begin);
        DWORD remaining = timeout == INFINITE ? INFINITE : (elapsed < timeout ? timeout - elapsed : 0);
        HANDLE events[]{event.Get(), stop};
        DWORD wait =
            MsgWaitForMultipleObjectsEx(stop ? 2 : 1, events, remaining, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (wait == WAIT_OBJECT_0) {
            done = GetOverlappedResult(pipe, &operation, &count, FALSE);
            if (!done)
                return HRESULT_FROM_WIN32(GetLastError());
        } else if (wait == WAIT_OBJECT_0 + (stop ? 2 : 1)) {
            MSG message{};
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        } else {
            CancelIoEx(pipe, &operation);
            GetOverlappedResult(pipe, &operation, &count, TRUE);
            return HRESULT_FROM_WIN32(wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : ERROR_CANCELLED);
        }
    }
    return count == size ? S_OK : HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);
}

}
