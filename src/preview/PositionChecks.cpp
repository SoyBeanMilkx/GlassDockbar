#include "module/taskbar/TaskbarPosition.h"
#include <cstdio>
#include <stdexcept>

namespace {

struct NativePosition {
    RECT monitor{};
    bool rewrite = false;
    std::vector<LONG> bottoms;
};

void Require(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
}

LRESULT CALLBACK NativeWindow(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<NativePosition*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (state && message == WM_WINDOWPOSCHANGING && state->rewrite) {
        auto& position = *reinterpret_cast<WINDOWPOS*>(lParam);
        RECT rect{};
        GetWindowRect(window, &rect);
        int height = position.flags & SWP_NOSIZE ? rect.bottom - rect.top : position.cy;
        position.x = rect.left;
        position.y = state->monitor.bottom - height;
        position.flags &= ~SWP_NOMOVE;
    }
    if (state && message == WM_WINDOWPOSCHANGED) {
        RECT rect{};
        GetWindowRect(window, &rect);
        state->bottoms.push_back(rect.bottom);
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}

int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    MONITORINFO info{sizeof(info), {}, {}, 0};
    GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &info);
    NativePosition state{info.rcMonitor, false, {}};
    WNDCLASSW type{};
    type.lpfnWndProc = NativeWindow;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"Shell_TrayWnd";
    RegisterClassW(&type);
    HWND window =
        CreateWindowExW(WS_EX_TOOLWINDOW, type.lpszClassName, L"", WS_POPUP, info.rcMonitor.left,
                        info.rcMonitor.bottom - 48, 800, 48, nullptr, nullptr, type.hInstance, nullptr);
    if (!window)
        return 1;
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));
    int result = 0;
    try {
        glass::TaskbarPosition position;
        Require(SUCCEEDED(position.Apply(10)), "Apply floating position");
        LONG expected = info.rcMonitor.bottom - MulDiv(10, GetDpiForWindow(window), 96);
        state.rewrite = true;
        state.bottoms.clear();
        SetWindowPos(window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        std::fprintf(stderr, "Native rewrite committed bottoms:");
        for (LONG bottom : state.bottoms)
            std::fprintf(stderr, " %ld", bottom);
        std::fprintf(stderr, " (expected %ld)\n", expected);
        RECT rect{};
        GetWindowRect(window, &rect);
        Require(rect.bottom == expected, "Native rewrite leaves the taskbar lifted");
        for (LONG bottom : state.bottoms)
            Require(bottom == expected, "Keep lifted position before native commit, including NOMOVE");
        state.rewrite = false;
        for (double lift : {24.0, 0.0, 10.0}) {
            Require(SUCCEEDED(position.Apply(lift)), "Change lift without a full style reset");
            GetWindowRect(window, &rect);
            Require(rect.bottom ==
                        info.rcMonitor.bottom - MulDiv(static_cast<int>(lift), GetDpiForWindow(window), 96),
                    "Changed lift must update the existing offset");
        }
        state.bottoms.clear();
        for (unsigned repeat = 0; repeat < 100; ++repeat)
            Require(SUCCEEDED(position.Apply(10)), "Repeat unchanged lift");
        Require(state.bottoms.empty(), "Repeated lift causes no extra moves");
        SetWindowPos(window, nullptr, rect.left, info.rcMonitor.bottom - 2, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        GetWindowRect(window, &rect);
        Require(rect.top == info.rcMonitor.bottom - 2, "Keep the native auto-hide position");
        SetWindowPos(window, nullptr, rect.left, info.rcMonitor.bottom - 48, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        GetWindowRect(window, &rect);
        Require(rect.bottom == expected, "Returning from hidden position restores the lift");
        Require(SUCCEEDED(position.Restore()), "Restore native position");
        GetWindowRect(window, &rect);
        Require(rect.bottom == info.rcMonitor.bottom, "Restore original screen edge");
        std::fprintf(stderr,
                     "PASS: native rewrite, changing lift, repeat events, hidden position and restoration\n");
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        result = 1;
    }
    DestroyWindow(window);
    return result;
}
