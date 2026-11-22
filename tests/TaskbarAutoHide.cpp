#include "module/taskbar/TaskbarPosition.h"
#include <cstdio>
#include <stdexcept>

namespace {

void Require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

LRESULT CALLBACK NativeTaskbar(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_WINDOWPOSCHANGING) {
        auto& pos = *reinterpret_cast<WINDOWPOS*>(lParam);
        if (!(pos.flags & SWP_NOSIZE) && pos.cx == 0 && pos.cy == 48) {
            pos.x += 16;
            pos.cx = 720;
        }
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

RECT Bounds(HWND window) {
    RECT rect{};
    Require(GetWindowRect(window, &rect), "read taskbar bounds");
    return rect;
}

}

int main() {
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        MONITORINFO info{sizeof(info), {}, {}, 0};
        Require(GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &info), "read monitor");
        WNDCLASSW type{};
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = L"Shell_TrayWnd";
        type.lpfnWndProc = NativeTaskbar;
        Require(RegisterClassW(&type) != 0, "register test taskbar");
        const auto& monitor = info.rcMonitor;
        const LONG left = monitor.left, bottom = monitor.bottom;
        HWND window = CreateWindowW(type.lpszClassName, L"", WS_POPUP, left, bottom - 48, 800, 48, nullptr,
                                    nullptr, type.hInstance, nullptr);
        Require(window != nullptr, "create test taskbar");
        glass::TaskbarPosition position;
        Require(SUCCEEDED(position.Apply(12, 60)), "apply Dock layout");
        const int dockBottom = bottom - MulDiv(12, GetDpiForWindow(window), 96);
        constexpr UINT flags = SWP_NOACTIVATE | SWP_NOZORDER;
        for (int cycle = 0; cycle < 3; ++cycle) {
            SetWindowPos(window, nullptr, left, bottom - 2, monitor.right - left, 48, flags);
            Require(Bounds(window).top == bottom - 2, "auto-hide leaves the native reveal strip");
            SetWindowPos(window, nullptr, left, bottom - 48, 0, 48, flags);
            RECT rect = Bounds(window);
            Require(rect.left == left + 16 && rect.right - rect.left == 720 && rect.bottom == dockBottom,
                    "disabling auto-hide preserves the width and origin negotiated by the shell");
            SetWindowPos(window, nullptr, rect.left, bottom - 50, 0, 50, flags);
            rect = Bounds(window);
            Require(rect.right - rect.left == 720 && rect.bottom == dockBottom,
                    "a zero-width placeholder cannot collapse a docked taskbar");
        }
        Require(SUCCEEDED(position.Restore()), "restore native layout");
        Require(Bounds(window).bottom == bottom, "restore the native taskbar edge");
        SetWindowPos(window, nullptr, left, bottom - 48, 0, 48, flags | SWP_NOSENDCHANGING);
        Require(Bounds(window).right == left, "start with a previously collapsed taskbar");
        Require(SUCCEEDED(position.Apply(12, 60)), "apply Dock layout to a collapsed taskbar");
        RECT recovered = Bounds(window);
        Require(recovered.left == left && recovered.right == monitor.right && recovered.bottom == dockBottom,
                "recover the monitor width when enabling Dock on a collapsed taskbar");
        Require(SUCCEEDED(position.Restore()), "restore the recovered taskbar");
        DestroyWindow(window);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
