#include "ExplorerMonitor.h"
#include "utils/GlassMessage.h"
#include "utils/Handle.h"
#include <ExplorerProtocol.h>
#include <filesystem>
#include <unordered_set>

namespace glass {
namespace {
constexpr UINT AttachMessage = WM_APP + 0x174;

bool IsExplorer(HWND window) {
    wchar_t type[64]{};
    GetClassNameW(window, type, std::size(type));
    if (wcscmp(type, L"CabinetWClass"))
        return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    wchar_t path[32768]{};
    DWORD size = std::size(path);
    return process && QueryFullProcessImageNameW(process.Get(), 0, path, &size) &&
           _wcsicmp(std::filesystem::path(path).filename().c_str(), L"explorer.exe") == 0;
}

void CALLBACK WindowEvent(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD,
                          DWORD) noexcept {
    if (!window || (event != EVENT_SYSTEM_MINIMIZEEND && (object != OBJID_WINDOW || child != CHILDID_SELF)))
        return;
    wchar_t type[64]{};
    GetClassNameW(window, type, std::size(type));
    if (!wcscmp(type, L"CabinetWClass"))
        PostThreadMessageW(GetCurrentThreadId(), AttachMessage, reinterpret_cast<WPARAM>(window), 0);
}

bool Attach(HWND window, HMODULE module, HOOKPROC callback, const GlassSettings& glass,
            const CornerSettings& corners) {
    if (!IsWindowVisible(window) || IsIconic(window) || !IsExplorer(window) ||
        GetPropW(window, explorer::WindowProperty))
        return true;
    HHOOK hook =
        SetWindowsHookExW(WH_CALLWNDPROC, callback, module, GetWindowThreadProcessId(window, nullptr));
    if (!hook)
        return false;
    DWORD_PTR result = 0;
    if (!SendMessageTimeoutW(window, CornerMessage(), 0, CornerPayload(corners),
                             SMTO_ABORTIFHUNG | SMTO_BLOCK, 1000, &result)) {
        UnhookWindowsHookEx(hook);
        return false;
    }
    SendMessageTimeoutW(window, explorer::ControlMessage(), GlassCommand(explorer::Enable, glass),
                        GlassPayload(glass), SMTO_ABORTIFHUNG | SMTO_BLOCK, 1000, &result);
    UnhookWindowsHookEx(hook);
    return GetPropW(window, explorer::WindowProperty) != nullptr;
}
}

std::vector<HWND> ExplorerWindows() {
    std::vector<HWND> result;
    EnumWindows(
        [](HWND window, LPARAM data) -> BOOL {
            try {
                if (IsExplorer(window))
                    reinterpret_cast<std::vector<HWND>*>(data)->push_back(window);
            } catch (...) {
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&result));
    return result;
}

HRESULT WatchExplorer(HMODULE module, HOOKPROC hook, HANDLE stop, const GlassSettings& glass,
                      const CornerSettings& corners) {
    MSG message{};
    PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
    HWINEVENTHOOK shown = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, WindowEvent, 0, 0,
                                          WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    HWINEVENTHOOK restored =
        SetWinEventHook(EVENT_SYSTEM_MINIMIZEEND, EVENT_SYSTEM_MINIMIZEEND, nullptr, WindowEvent, 0, 0,
                        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    struct Hooks {
        HWINEVENTHOOK shown, restored;
        ~Hooks() {
            if (shown)
                UnhookWinEvent(shown);
            if (restored)
                UnhookWinEvent(restored);
        }
    } hooks{shown, restored};
    if (!shown || !restored)
        return HRESULT_FROM_WIN32(GetLastError());
    auto windows = ExplorerWindows();
    std::unordered_set<HWND> pending(windows.begin(), windows.end());
    ULONGLONG retry = 0;
    while (WaitForSingleObject(stop, 0) != WAIT_OBJECT_0) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == AttachMessage) {
                HWND window = reinterpret_cast<HWND>(message.wParam);
                if (!pending.contains(window) && !Attach(window, module, hook, glass, corners))
                    pending.insert(window);
            } else {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        ULONGLONG now = GetTickCount64();
        if (!pending.empty() && now >= retry) {
            std::erase_if(pending, [&](HWND window) { return Attach(window, module, hook, glass, corners); });
            retry = GetTickCount64() + 1000;
        }
        now = GetTickCount64();
        DWORD timeout = pending.empty() ? INFINITE : static_cast<DWORD>(retry > now ? retry - now : 0);
        DWORD wait = MsgWaitForMultipleObjectsEx(1, &stop, timeout, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (wait == WAIT_FAILED)
            return HRESULT_FROM_WIN32(GetLastError());
    }
    return S_OK;
}
}
