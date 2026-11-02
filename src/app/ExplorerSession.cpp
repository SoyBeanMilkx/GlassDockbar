#include "ExplorerSession.h"
#include <string>

namespace glass {

DWORD FindExplorer() {
    HWND taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
    DWORD processId = 0;
    GetWindowThreadProcessId(taskbar, &processId);
    DWORD targetSession = 0;
    DWORD ownSession = 0;
    if (!processId || !ProcessIdToSessionId(processId, &targetSession) ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &ownSession) || targetSession != ownSession) {
        return 0;
    }
    return processId;
}

Handle OpenExplorer(DWORD processId) {
    return Handle(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId));
}

std::wstring SessionObjectName(const wchar_t* suffix) {
    DWORD sessionId = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &sessionId);
    return L"Local\\GlassDockbar." + std::to_wstring(sessionId) + L"." + suffix;
}

}
