#include "MaximizedLayout.h"
#include "WindowPolicy.h"
#include <dwmapi.h>

namespace glass::window {

void MaximizedLayout::Apply(HWND window, const RECT& work) {
    DWORD cloaked = 0;
    MONITORINFO info{sizeof(info), {}, {}, 0};
    HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONULL);
    if (!IsZoomed(window) || !IsWindowVisible(window) || IsIconic(window) ||
        ClassifyWindow(window) != WindowRole::Application || !GetMonitorInfoW(monitor, &info) ||
        FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked ||
        IsFullscreen(window, info.rcMonitor)) {
        Forget(window);
        return;
    }
    Target next{work, monitor, GetWindowThreadProcessId(window, nullptr), GetDpiForWindow(window)};
    auto previous = m_targets.find(window);
    if (previous != m_targets.end()) {
        const auto& target = previous->second;
        if (target.monitor == next.monitor && target.thread == next.thread && target.dpi == next.dpi &&
            EqualRect(&target.work, &next.work))
            return;
    }
    RECT rect{}, visible{};
    if (!GetWindowRect(window, &rect) ||
        FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &visible, sizeof(visible))))
        return;
    RECT inset{visible.left - rect.left, visible.top - rect.top, rect.right - visible.right,
               rect.bottom - visible.bottom};
    for (LONG edge : {inset.left, inset.top, inset.right, inset.bottom}) {
        if (edge < 0 || edge > static_cast<LONG>(next.dpi / 3))
            return;
    }
    RECT target{work.left - inset.left, work.top - inset.top, work.right + inset.right,
                work.bottom + inset.bottom};
    if (!EqualRect(&target, &rect) &&
        !SetWindowPos(window, nullptr, target.left, target.top, target.right - target.left,
                      target.bottom - target.top,
                      SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS))
        return;
    // The application may constrain an accepted request; do not fight its resulting bounds.
    m_targets.insert_or_assign(window, next);
}

void MaximizedLayout::Forget(HWND window) {
    m_targets.erase(window);
}

}
