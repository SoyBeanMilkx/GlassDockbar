#include "TaskbarPosition.h"
#include "utils/Logging.h"
#include <cmath>
#include <commctrl.h>

namespace glass {
namespace {

bool MonitorBounds(HWND window, RECT& bounds) {
    MONITORINFO monitor{sizeof(monitor), {}, {}, 0};
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
        return false;
    }
    bounds = monitor.rcMonitor;
    return true;
}

}

TaskbarPosition::~TaskbarPosition() {
    HRESULT hr = Restore();
    if (FAILED(hr)) {
        Log(L"Cannot restore taskbar position", hr);
    }
}

HRESULT TaskbarPosition::Apply(double lift) {
    struct Enumeration {
        std::vector<HWND> windows;
        HRESULT result = S_OK;
    } found;
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND window, LPARAM data) -> BOOL {
            auto& found = *reinterpret_cast<Enumeration*>(data);
            wchar_t type[64]{};
            GetClassNameW(window, type, std::size(type));
            if (wcscmp(type, L"Shell_TrayWnd") && wcscmp(type, L"Shell_SecondaryTrayWnd")) {
                return TRUE;
            }
            try {
                found.windows.push_back(window);
                return TRUE;
            } catch (...) {
                found.result = E_OUTOFMEMORY;
                return FALSE;
            }
        },
        reinterpret_cast<LPARAM>(&found));
    if (FAILED(found.result)) {
        return found.result;
    }
    for (HWND handle : found.windows) {
        Window* state = nullptr;
        for (const auto& window : m_windows) {
            if (window->handle == handle) {
                state = window.get();
                break;
            }
        }
        if (!state) {
            auto window = std::make_unique<Window>(Window{handle});
            state = window.get();
            m_windows.push_back(std::move(window));
            if (!SetWindowSubclass(handle, WindowProc, reinterpret_cast<UINT_PTR>(this),
                                   reinterpret_cast<DWORD_PTR>(state))) {
                m_windows.pop_back();
                return E_FAIL;
            }
        }
        int offset = static_cast<int>(std::lround(lift * GetDpiForWindow(handle) / 96.0));
        int previousOffset = state->offset;
        state->offset = offset;
        HRESULT hr = Reposition(*state, previousOffset);
        if (FAILED(hr)) {
            state->offset = previousOffset;
            return hr;
        }
    }
    return S_OK;
}

HRESULT TaskbarPosition::Reposition(Window& state, int previousOffset) {
    if (!state.handle || state.restoring || state.positioning) {
        return S_OK;
    }
    RECT rect{}, monitor{};
    if (!GetWindowRect(state.handle, &rect) || !MonitorBounds(state.handle, monitor)) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    if (std::abs(rect.bottom - monitor.bottom) > 2 &&
        std::abs(rect.bottom + previousOffset - monitor.bottom) > 2) {
        return S_OK;
    }
    int top = monitor.bottom - (rect.bottom - rect.top) - state.offset;
    if (rect.top == top) {
        return S_OK;
    }
    state.positioning = true;
    BOOL moved = SetWindowPos(state.handle, nullptr, rect.left, top, 0, 0,
                              SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER);
    state.positioning = false;
    return moved ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

LRESULT CALLBACK TaskbarPosition::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                             UINT_PTR subclass, DWORD_PTR data) {
    auto& state = *reinterpret_cast<Window*>(data);
    if (message == WM_WINDOWPOSCHANGING && state.offset) {
        const auto requested = *reinterpret_cast<WINDOWPOS*>(lParam);
        LRESULT result = DefSubclassProc(window, message, wParam, lParam);
        auto& position = *reinterpret_cast<WINDOWPOS*>(lParam);
        RECT rect{}, monitor{};
        if ((!(position.flags & SWP_NOMOVE) || !(requested.flags & SWP_NOMOVE)) &&
            GetWindowRect(window, &rect) && MonitorBounds(window, monitor)) {
            int height = position.flags & SWP_NOSIZE ? rect.bottom - rect.top : position.cy;
            int bottom = (position.flags & SWP_NOMOVE ? rect.top : position.y) + height;
            int requestedBottom = requested.y + height;
            if (std::abs(bottom - monitor.bottom) <= 2 ||
                std::abs(bottom + state.offset - monitor.bottom) <= 2 ||
                (!(requested.flags & SWP_NOMOVE) &&
                 (std::abs(requestedBottom - monitor.bottom) <= 2 ||
                  std::abs(requestedBottom + state.offset - monitor.bottom) <= 2))) {
                position.flags &= ~SWP_NOMOVE;
                if (!(requested.flags & SWP_NOMOVE)) {
                    position.x = requested.x;
                }
                position.y = monitor.bottom - height - (state.restoring ? 0 : state.offset);
            }
        }
        return result;
    } else if (message == WM_WINDOWPOSCHANGED) {
        LRESULT result = DefSubclassProc(window, message, wParam, lParam);
        HRESULT hr = Reposition(state, state.offset);
        if (FAILED(hr)) {
            Log(L"Cannot maintain taskbar position", hr);
        }
        return result;
    } else if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(window, WindowProc, subclass);
        state.handle = nullptr;
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

HRESULT TaskbarPosition::Restore() {
    HRESULT result = S_OK;
    for (const auto& state : m_windows) {
        if (!state->handle) {
            continue;
        }
        HWND window = state->handle;
        RECT rect{}, monitor{};
        if (state->offset && GetWindowRect(window, &rect) && MonitorBounds(window, monitor) &&
            std::abs(rect.bottom + state->offset - monitor.bottom) <= 2) {
            state->restoring = true;
            BOOL moved = SetWindowPos(window, nullptr, rect.left, rect.top + state->offset, 0, 0,
                                      SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER);
            state->restoring = false;
            if (!moved) {
                result = HRESULT_FROM_WIN32(GetLastError());
                continue;
            }
        }
        if (!RemoveWindowSubclass(window, WindowProc, reinterpret_cast<UINT_PTR>(this))) {
            result = E_FAIL;
            continue;
        }
        state->handle = nullptr;
    }
    if (SUCCEEDED(result)) {
        m_windows.clear();
    }
    return result;
}

}
