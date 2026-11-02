#include "window/DesktopLayout.h"
#include <algorithm>
#include <cstdio>
#include <dwmapi.h>
#include <stdexcept>
#include <string_view>

namespace {

void Require(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
}

void Pump() {
    ULONGLONG until = GetTickCount64() + 500;
    do {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        MsgWaitForMultipleObjectsEx(0, nullptr, 10, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    } while (GetTickCount64() < until);
    DwmFlush();
}

MONITORINFO Monitor(HWND window) {
    MONITORINFO info{sizeof(info), {}, {}, 0};
    Require(GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info), "Read monitor");
    return info;
}

void Print(const char* label, const RECT& rect) {
    std::fprintf(stderr, "%s: %ld,%ld - %ld,%ld\n", label, rect.left, rect.top, rect.right, rect.bottom);
}

bool Above(HWND first, HWND second) {
    for (HWND next = GetWindow(first, GW_HWNDPREV); next; next = GetWindow(next, GW_HWNDPREV)) {
        if (next == second)
            return false;
    }
    return true;
}

void CheckGeometry() {
    using namespace glass::window;
    RECT monitor{-2560, -1440, 0, 0}, work{-2520, -1440, 0, -60}, dock{-2560, -72, 0, -12};
    auto above = MaximizeArea(monitor, work, dock, {MaximizeMode::AboveDock, 8}, 144);
    auto overlay = MaximizeArea(monitor, work, dock, {MaximizeMode::OverlayDock, 8}, 144);
    Require(above.bottom == -84 && above.left == work.left, "Scaled gap on negative monitor coordinates");
    Require(overlay.bottom == 0 && overlay.left == work.left, "Release only bottom taskbar reservation");
    work.bottom = -100;
    overlay = MaximizeArea(monitor, work, dock, {MaximizeMode::CoverDock, 8}, 144);
    Require(overlay.bottom == -40, "Keep other bottom reservations");
}

void CheckDesktop() {
    struct Result {
        unsigned examined = 0;
        unsigned covered = 0;
    } result;
    EnumWindows(
        [](HWND window, LPARAM data) -> BOOL {
            wchar_t type[64]{};
            GetClassNameW(window, type, std::size(type));
            if (window != GetShellWindow() && wcscmp(type, L"Progman") && wcscmp(type, L"WorkerW") &&
                wcscmp(type, L"Shell_TrayWnd") && wcscmp(type, L"Shell_SecondaryTrayWnd") &&
                wcscmp(type, L"XamlExplorerHostIslandWindow"))
                return TRUE;
            auto& result = *reinterpret_cast<Result*>(data);
            ++result.examined;
            HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
            for (auto mode :
                 {glass::window::MaximizeMode::AboveDock, glass::window::MaximizeMode::OverlayDock,
                  glass::window::MaximizeMode::CoverDock}) {
                bool cover = glass::window::ShouldCoverDock(window, monitor, mode);
                if (cover) {
                    std::fprintf(stderr, "Desktop misclassified: %ls hwnd=%p mode=%u\n", type,
                                 static_cast<void*>(window), static_cast<unsigned>(mode));
                    ++result.covered;
                }
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&result));
    Require(result.examined > 0, "Desktop windows are available");
    Require(result.covered == 0, "Desktop and taskbar must never cover Dock");
    std::fprintf(stderr, "PASS: %u Shell surfaces excluded in all three modes\n", result.examined);
}

LRESULT CALLBACK CountPositions(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_WINDOWPOSCHANGING) {
        auto* count = reinterpret_cast<unsigned*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (count)
            ++*count;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void CheckLayerPolicy(HWND application) {
    using namespace glass::window;
    HMONITOR monitor = MonitorFromWindow(application, MONITOR_DEFAULTTONEAREST);
    auto screen = Monitor(application).rcMonitor;
    WNDCLASSW type{};
    type.lpfnWndProc = CountPositions;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"GlassDockbar.LayerCheck";
    RegisterClassW(&type);
    HWND bar = CreateWindowExW(WS_EX_TOOLWINDOW, type.lpszClassName, L"", WS_POPUP, 0, 0, 20, 20, nullptr,
                               nullptr, type.hInstance, nullptr);
    HWND popup = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, type.lpszClassName, L"", WS_POPUP,
                                 screen.left, screen.top, screen.right - screen.left,
                                 screen.bottom - screen.top, nullptr, nullptr, type.hInstance, nullptr);
    struct Cleanup {
        HWND bar, popup;
        ~Cleanup() {
            SetWindowLongPtrW(bar, GWLP_USERDATA, 0);
            DestroyWindow(popup);
            DestroyWindow(bar);
        }
    } cleanup{bar, popup};
    Require(bar && popup, "Create layer fixtures");
    ShowWindow(popup, SW_SHOWNOACTIVATE);
    Require(ClassifyWindow(application) == WindowRole::Application, "Ordinary application remains managed");
    for (LONG_PTR extended :
         {LONG_PTR(WS_EX_TOOLWINDOW | WS_EX_TOPMOST), LONG_PTR(WS_EX_NOACTIVATE), LONG_PTR(0)}) {
        SetWindowLongPtrW(popup, GWL_EXSTYLE, extended);
        if (!extended)
            SetWindowLongPtrW(popup, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(application));
        Require(ClassifyWindow(popup) == WindowRole::Transient,
                "Tool, no-activate and owned popups are transient");
        for (auto mode : {MaximizeMode::AboveDock, MaximizeMode::OverlayDock, MaximizeMode::CoverDock})
            Require(ResolveDockLayer(popup, monitor, mode).placement == LayerPlacement::Native,
                    "Fullscreen transient surfaces retain native layering");
    }
    auto transient = ResolveDockLayer(popup, monitor, MaximizeMode::CoverDock);
    auto cover = ResolveDockLayer(application, monitor, MaximizeMode::CoverDock);
    Require(cover.placement == LayerPlacement::Behind, "Maximized application covers Dock in cover mode");
    WindowLayer layer;
    unsigned positions = 0;
    SetWindowLongPtrW(bar, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&positions));
    LayerTarget raised{LayerPlacement::Topmost};
    Require(SUCCEEDED(layer.Apply(bar, raised)), "Apply first layer transition");
    Require(positions == 1, "One position request for a layer transition");
    SetWindowPos(bar, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    positions = 0;
    for (unsigned event = 0; event < 100; ++event)
        Require(layer.Apply(bar, raised) == S_FALSE, "Reorder feedback must not reapply the same decision");
    Require(positions == 0, "No position requests from unchanged foreground feedback");
    Require(SUCCEEDED(layer.Apply(bar, transient)), "Yield to a transient surface");
    Require(positions == 0, "Transient foreground does not reorder Dock");
    Require(SUCCEEDED(layer.Apply(bar, raised)), "Resume application policy after popup closes");
    Require(positions == 1, "Closing popup applies one layer transition");
    for (unsigned round = 0; round < 10; ++round) {
        Require(SUCCEEDED(layer.Apply(bar, cover)), "Enter covered state");
        Require(SUCCEEDED(layer.Apply(bar, transient)), "Preserve native preview ordering");
        Require(SUCCEEDED(layer.Apply(bar, raised)), "Return from preview to desktop state");
    }
    SetWindowLongPtrW(bar, GWLP_USERDATA, 0);
    std::fprintf(stderr,
                 "PASS: full-screen transient roles, raw popup ownership and bounded layer transitions\n");
}

struct SizeConstraint {
    unsigned requests = 0;
};

LRESULT CALLBACK ConstrainedWindow(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<SizeConstraint*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    LRESULT result = DefWindowProcW(window, message, wParam, lParam);
    if (state && message == WM_WINDOWPOSCHANGING) {
        auto& position = *reinterpret_cast<WINDOWPOS*>(lParam);
        if (!(position.flags & SWP_NOSIZE)) {
            ++state->requests;
            position.cx = std::min(position.cx, 900);
        }
    }
    return result;
}

void CheckSizeConstraints() {
    WNDCLASSW type{};
    type.lpfnWndProc = ConstrainedWindow;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"GlassDockbar.ConstraintCheck";
    RegisterClassW(&type);
    SizeConstraint state;
    HWND window =
        CreateWindowExW(0, type.lpszClassName, L"GlassDockbar constraint check", WS_OVERLAPPEDWINDOW, 100,
                        100, 700, 450, nullptr, nullptr, type.hInstance, nullptr);
    Require(window != nullptr, "Create constrained application");
    struct Cleanup {
        HWND window;
        ~Cleanup() {
            DestroyWindow(window);
        }
    } cleanup{window};
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));
    ShowWindow(window, SW_SHOWMAXIMIZED);
    Pump();
    glass::window::DesktopLayout layout;
    Require(SUCCEEDED(layout.Start({glass::window::MaximizeMode::OverlayDock, 8})),
            "Start constrained layout");
    Pump();
    state.requests = 0;
    for (unsigned event = 0; event < 5; ++event) {
        NotifyWinEvent(EVENT_OBJECT_LOCATIONCHANGE, window, OBJID_WINDOW, CHILDID_SELF);
        Pump();
    }
    std::fprintf(stderr, "Constrained application: %u repeated resize requests\n", state.requests);
    Require(state.requests == 0, "Native size constraints must not cause repeated resize requests");
    ShowWindow(window, SW_MINIMIZE);
    Pump();
    ShowWindow(window, SW_SHOWMAXIMIZED);
    Pump();
    state.requests = 0;
    NotifyWinEvent(EVENT_OBJECT_LOCATIONCHANGE, window, OBJID_WINDOW, CHILDID_SELF);
    Pump();
    Require(state.requests == 0, "Restored constrained window remains stable");
    RECT rect{};
    GetWindowRect(window, &rect);
    Require(IsZoomed(window) && rect.right - rect.left == 900, "Keep the application size constraint");
    Require(SUCCEEDED(layout.Stop()), "Restore constrained layout");
}

}

int main(int argc, char** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (argc == 2 && std::string_view(argv[1]) == "--desktop") {
        try {
            CheckDesktop();
            return 0;
        } catch (const std::exception& error) {
            std::fprintf(stderr, "FAIL: %s\n", error.what());
            return 1;
        }
    }
    HWND dock = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!dock)
        return 1;
    WNDCLASSW type{};
    type.lpfnWndProc = DefWindowProcW;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"GlassDockbar.LayoutCheck";
    type.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&type);
    HWND window = CreateWindowExW(0, type.lpszClassName, L"GlassDockbar layout check", WS_OVERLAPPEDWINDOW,
                                  120, 120, 700, 450, nullptr, nullptr, type.hInstance, nullptr);
    if (!window)
        return 1;
    int result = 0;
    try {
        CheckGeometry();
        CheckDesktop();
        CheckSizeConstraints();
        auto original = Monitor(dock);
        Print("original work", original.rcWork);
        WINDOWPLACEMENT placement{sizeof(placement), 0, 0, {}, {}, {}};
        GetWindowPlacement(window, &placement);
        ShowWindow(window, SW_SHOWMAXIMIZED);
        SetForegroundWindow(window);
        Pump();
        CheckLayerPolicy(window);
        for (auto mode : {glass::window::MaximizeMode::AboveDock, glass::window::MaximizeMode::OverlayDock,
                          glass::window::MaximizeMode::CoverDock}) {
            glass::window::DesktopLayout layout;
            Require(SUCCEEDED(layout.Start({mode, 8})), "Start desktop layout");
            Pump();
            RECT bar{}, visible{}, rect{};
            GetWindowRect(dock, &bar);
            GetWindowRect(window, &rect);
            DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &visible, sizeof(visible));
            auto current = Monitor(dock);
            auto expected = glass::window::MaximizeArea(original.rcMonitor, original.rcWork, bar, {mode, 8},
                                                        GetDpiForWindow(dock));
            std::fprintf(stderr, "mode=%u zoomed=%d dockAbove=%d\n", static_cast<unsigned>(mode),
                         IsZoomed(window), Above(dock, window));
            Print("work", current.rcWork);
            Print("frame", visible);
            Print("window", rect);
            Print("dock", bar);
            Require(EqualRect(&current.rcWork, &expected), "Actual work area matches mode");
            Require(IsZoomed(window) && EqualRect(&visible, &expected),
                    "Maximized visible frame matches work area");
            Require(Above(dock, window) == (mode != glass::window::MaximizeMode::CoverDock),
                    "Dock Z order matches mode");
            for (unsigned sample = 0; sample < 3; ++sample) {
                Pump();
                current = Monitor(dock);
                Require(EqualRect(&current.rcWork, &expected), "Work area remains stable");
            }
            ShowWindow(window, SW_MINIMIZE);
            Pump();
            ShowWindow(window, SW_SHOWMAXIMIZED);
            SetForegroundWindow(window);
            Pump();
            DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &visible, sizeof(visible));
            Require(EqualRect(&visible, &expected), "Restored maximum retains policy");
            LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
            SetWindowLongPtrW(window, GWL_STYLE, (style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
            const auto& screen = original.rcMonitor;
            SetWindowPos(window, nullptr, screen.left, screen.top, screen.right - screen.left,
                         screen.bottom - screen.top, SWP_FRAMECHANGED | SWP_NOZORDER);
            Pump();
            GetWindowRect(window, &rect);
            Require(EqualRect(&rect, &screen), "Keep borderless fullscreen bounds");
            Require(!Above(dock, window), "Fullscreen covers Dock in every mode");
            SetWindowLongPtrW(window, GWL_STYLE, style);
            ShowWindow(window, SW_RESTORE);
            ShowWindow(window, SW_SHOWMAXIMIZED);
            Pump();
            Require(SUCCEEDED(layout.Stop()), "Stop desktop layout");
            Pump();
            current = Monitor(dock);
            Require(EqualRect(&current.rcWork, &original.rcWork), "Restore original work area");
            DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &visible, sizeof(visible));
            Require(EqualRect(&visible, &original.rcWork), "Restore maximized frame");
        }
        ShowWindow(window, SW_RESTORE);
        Pump();
        WINDOWPLACEMENT restored{sizeof(restored), 0, 0, {}, {}, {}};
        GetWindowPlacement(window, &restored);
        Require(EqualRect(&placement.rcNormalPosition, &restored.rcNormalPosition), "Keep normal placement");
        std::fprintf(stderr, "PASS: three modes, visible bounds, Z order, DPI geometry and restoration\n");
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        result = 1;
    }
    DestroyWindow(window);
    return result;
}
