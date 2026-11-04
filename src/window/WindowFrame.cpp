#include "WindowFrame.h"
#include <dwmapi.h>

namespace glass::window {
namespace {
constexpr DWORD CornerPreference = 33, BorderColor = 34;
constexpr DWORD NoBorder = 0xfffffffe;
constexpr DWORD DefaultBorder = 0xffffffff;
}

WindowFrame::~WindowFrame() {
    Reset();
}

HRESULT WindowFrame::Attach(HWND window, double radius) {
    Reset();
    if (!IsWindow(window) || (radius != 0 && radius != 4 && radius != 8))
        return E_INVALIDARG;
    m_radius = radius;
    m_border = DefaultBorder;
    // Border color is write-only on some builds; restore the system default there.
    HRESULT hr = DwmGetWindowAttribute(window, BorderColor, &m_border, sizeof(m_border));
    if (FAILED(hr))
        m_border = DefaultBorder;
    hr = DwmGetWindowAttribute(window, CornerPreference, &m_corners, sizeof(m_corners));
    if (SUCCEEDED(hr))
        m_window = window;
    return hr;
}

HRESULT WindowFrame::Enable(bool enabled) {
    if (!m_window)
        return E_UNEXPECTED;
    if (!enabled) {
        if (!m_enabled)
            return S_OK;
        m_enabled = false;
        HRESULT hr = DwmSetWindowAttribute(m_window, BorderColor, &m_border, sizeof(m_border));
        HRESULT corners = DwmSetWindowAttribute(m_window, CornerPreference, &m_corners, sizeof(m_corners));
        return FAILED(hr) ? hr : corners;
    }
    if (m_enabled)
        return S_OK;
    m_enabled = true;
    HRESULT hr = DwmSetWindowAttribute(m_window, BorderColor, &NoBorder, sizeof(NoBorder));
    DWORD rounding = m_radius == 0 ? 1 : m_radius == 4 ? 3 : 2;
    if (SUCCEEDED(hr))
        hr = DwmSetWindowAttribute(m_window, CornerPreference, &rounding, sizeof(rounding));
    if (FAILED(hr))
        Enable(false);
    return hr;
}

HRESULT WindowFrame::Geometry(FrameGeometry& geometry) const {
    if (!m_window)
        return E_UNEXPECTED;
    HRESULT hr = DwmGetWindowAttribute(m_window, DWMWA_EXTENDED_FRAME_BOUNDS, &geometry.bounds,
                                       sizeof(geometry.bounds));
    if (FAILED(hr))
        return hr;
    geometry.radius = IsZoomed(m_window) ? 0 : m_radius;
    if (IsZoomed(m_window)) {
        MONITORINFO monitor{sizeof(monitor), {}, {}, 0};
        if (GetMonitorInfoW(MonitorFromWindow(m_window, MONITOR_DEFAULTTONEAREST), &monitor))
            IntersectRect(&geometry.bounds, &geometry.bounds, &monitor.rcWork);
    }
    return IsRectEmpty(&geometry.bounds) ? S_FALSE : S_OK;
}

void WindowFrame::Reset() {
    if (m_window && IsWindow(m_window))
        Enable(false);
    m_window = nullptr;
    m_enabled = false;
}

}
