#include "SurfaceVisibility.h"
#include "SurfaceHost.h"
#include <dwmapi.h>

namespace glass::material::win32 {
namespace {

bool Covers(HWND window, const RECT& bounds) {
    auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (!IsWindowVisible(window) || IsIconic(window) ||
        (style & (WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP)) ||
        GetPropW(window, MaterialHostProperty) ||
        GetPropW(GetWindow(window, GW_HWNDNEXT), MaterialHostProperty) == window)
        return false;
    DWORD cloaked = 0;
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked)
        return false;
    RECT client{}, overlap{};
    POINT origin{};
    if (!GetClientRect(window, &client) || !ClientToScreen(window, &origin))
        return false;
    OffsetRect(&client, origin.x, origin.y);
    if (!IntersectRect(&overlap, &client, &bounds) || !EqualRect(&overlap, &bounds))
        return false;
    HRGN region = CreateRectRgn(0, 0, 0, 0);
    if (!region)
        return false;
    int shape = GetWindowRgn(window, region);
    bool full = shape == ERROR;
    if (shape == SIMPLEREGION || shape == COMPLEXREGION) {
        RECT frame{};
        if (GetWindowRect(window, &frame)) {
            HRGN remaining = CreateRectRgn(bounds.left - frame.left, bounds.top - frame.top,
                                           bounds.right - frame.left, bounds.bottom - frame.top);
            if (remaining) {
                full = CombineRgn(remaining, remaining, region, RGN_DIFF) == NULLREGION;
                DeleteObject(remaining);
            }
        }
    }
    DeleteObject(region);
    return full;
}

}

bool SurfaceVisibility::Covered(HWND host, const RECT& bounds, bool sceneChanged) {
    if (!sceneChanged && m_host == host && EqualRect(&m_bounds, &bounds))
        return m_covered;
    m_host = host;
    m_bounds = bounds;
    m_covered = false;
    unsigned visited = 0;
    for (HWND window = GetWindow(host, GW_HWNDPREV); window && ++visited <= 4096;
         window = GetWindow(window, GW_HWNDPREV)) {
        if (Covers(window, bounds)) {
            m_covered = true;
            break;
        }
    }
    return m_covered;
}

}
