#pragma once
#include <Settings.h>
#include <algorithm>
#include <cmath>
#include <windows.h>

namespace glass::gui {
inline int DockWidthLimit(HWND window) {
    MONITORINFO monitor{sizeof(monitor), {}, {}, 0};
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor))
        return 1920;
    return std::clamp(static_cast<int>(std::floor((monitor.rcMonitor.right - monitor.rcMonitor.left) * 96.0 /
                                                  GetDpiForWindow(window))),
                      1, Settings::MaxWidth);
}
}
