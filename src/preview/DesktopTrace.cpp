#include "window/DesktopLayout.h"
#include <cstdio>
#include <string>
#include <windows.h>

namespace {

std::wstring Type(HWND window) {
    wchar_t value[128]{};
    GetClassNameW(window, value, std::size(value));
    return value;
}

void PrintWindow(const char* name, HWND window) {
    RECT rect{};
    GetWindowRect(window, &rect);
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    std::fprintf(stderr, "%s %p %ls pid=%lu rect=%ld,%ld,%ld,%ld style=%llx ex=%llx\n", name,
                 static_cast<void*>(window), Type(window).c_str(), process, rect.left, rect.top, rect.right,
                 rect.bottom, static_cast<unsigned long long>(GetWindowLongPtrW(window, GWL_STYLE)),
                 static_cast<unsigned long long>(GetWindowLongPtrW(window, GWL_EXSTYLE)));
}

}

int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HWND dock = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!dock)
        return 1;
    HMONITOR monitor = MonitorFromWindow(dock, MONITOR_DEFAULTTONEAREST);
    DWORD shell = 0;
    GetWindowThreadProcessId(dock, &shell);
    EnumWindows(
        [](HWND window, LPARAM data) -> BOOL {
            DWORD process = 0;
            GetWindowThreadProcessId(window, &process);
            if (process == static_cast<DWORD>(data))
                PrintWindow("shell", window);
            return TRUE;
        },
        shell);
    ULONGLONG start = GetTickCount64();
    HWND previousForeground = nullptr;
    RECT previousRect{};
    LONG_PTR previousTop = -1;
    LONG previousWork = -1;
    unsigned changed = 0;
    std::fprintf(stderr, "TRACE READY: 120 seconds, read only\n");
    while (GetTickCount64() - start < 120000) {
        HWND foreground = GetForegroundWindow();
        HWND owner = GetAncestor(foreground, GA_ROOTOWNER);
        RECT rect{};
        GetWindowRect(dock, &rect);
        LONG_PTR top = GetWindowLongPtrW(dock, GWL_EXSTYLE) & WS_EX_TOPMOST;
        MONITORINFO info{sizeof(info), {}, {}, 0};
        GetMonitorInfoW(monitor, &info);
        if (foreground != previousForeground || !EqualRect(&rect, &previousRect) || top != previousTop ||
            info.rcWork.bottom != previousWork) {
            std::fprintf(
                stderr, "t=%llu dock=%ld,%ld,%ld,%ld top=%d work=%ld cover=%d role=%u layer=%u\n",
                GetTickCount64() - start, rect.left, rect.top, rect.right, rect.bottom, top != 0,
                info.rcWork.bottom,
                glass::window::ShouldCoverDock(foreground, monitor, glass::window::MaximizeMode::OverlayDock),
                static_cast<unsigned>(glass::window::ClassifyWindow(foreground)),
                static_cast<unsigned>(glass::window::ResolveDockLayer(
                                          foreground, monitor, glass::window::MaximizeMode::OverlayDock)
                                          .placement));
            PrintWindow("foreground", foreground);
            if (owner != foreground)
                PrintWindow("owner", owner);
            if (foreground != previousForeground) {
                EnumWindows(
                    [](HWND window, LPARAM data) -> BOOL {
                        DWORD process = 0;
                        GetWindowThreadProcessId(window, &process);
                        if (process == static_cast<DWORD>(data) && IsWindowVisible(window))
                            PrintWindow("visible-shell", window);
                        return TRUE;
                    },
                    shell);
            }
            previousForeground = foreground;
            previousRect = rect;
            previousTop = top;
            previousWork = info.rcWork.bottom;
            ++changed;
        }
        Sleep(16);
    }
    std::fprintf(stderr, "TRACE END: %u changes\n", changed);
}
