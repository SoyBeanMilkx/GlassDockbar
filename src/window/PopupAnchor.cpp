#include "PopupAnchor.h"
#include <algorithm>
#include <cstdint>
#include <iterator>

namespace glass::window {

void PopupAnchor::Publish(HWND window, POINT clientPoint) {
    if (m_window != window)
        Reset();
    if (!window)
        return;
    auto packed = static_cast<std::uint32_t>(clientPoint.x) |
                  (static_cast<std::uint64_t>(static_cast<std::uint32_t>(clientPoint.y)) << 32);
    if (SetPropW(window, QuickSettingsAnchor, reinterpret_cast<HANDLE>(packed)))
        m_window = window;
}

void PopupAnchor::Reset() {
    if (m_window)
        RemovePropW(m_window, QuickSettingsAnchor);
    m_window = nullptr;
}

std::optional<POINT> PopupAnchor::Read(HMONITOR monitor) {
    struct Search {
        HMONITOR monitor;
        std::optional<POINT> point;
    } search{monitor, {}};
    EnumWindows(
        [](HWND window, LPARAM context) -> BOOL {
            auto &search = *reinterpret_cast<Search *>(context);
            wchar_t type[64]{};
            GetClassNameW(window, type, std::size(type));
            if (wcscmp(type, L"Shell_TrayWnd") && wcscmp(type, L"Shell_SecondaryTrayWnd"))
                return TRUE;
            if (MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) != search.monitor)
                return TRUE;
            auto packed = reinterpret_cast<std::uint64_t>(GetPropW(window, QuickSettingsAnchor));
            if (!packed)
                return TRUE;
            POINT point{static_cast<LONG>(packed), static_cast<LONG>(packed >> 32)};
            if (ClientToScreen(window, &point))
                search.point = point;
            return !search.point.has_value();
        },
        reinterpret_cast<LPARAM>(&search));
    return search.point;
}

POINT PlaceAbove(POINT anchor, SIZE panel, RECT workArea, int gap) {
    return {std::clamp(anchor.x - panel.cx / 2, workArea.left,
                       std::max(workArea.left, workArea.right - panel.cx)),
            std::clamp(anchor.y - gap - panel.cy, workArea.top,
                       std::max(workArea.top, workArea.bottom - panel.cy))};
}

} // namespace glass::window
