#include "OverflowSurface.h"
#include "material/PopupStyle.h"
#include "module/xaml/GlassBrush.h"
#include "utils/Logging.h"
#include <algorithm>
#include <commctrl.h>

namespace glass {
namespace {

HWND OverflowWindow() {
    struct Result {
        HWND window = nullptr;
        unsigned count = 0;
    } result;
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND window, LPARAM data) -> BOOL {
            wchar_t type[64]{};
            GetClassNameW(window, type, std::size(type));
            if (!wcscmp(type, L"TopLevelWindowForOverflowXamlIsland") ||
                !wcscmp(type, L"NotifyIconOverflowWindow")) {
                auto& result = *reinterpret_cast<Result*>(data);
                result.window = window;
                ++result.count;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&result));
    return result.count == 1 ? result.window : nullptr;
}

} // namespace

OverflowSurface::OverflowSurface(Element background, std::function<void()> invalidate)
    : m_background(std::move(background)), m_invalidate(std::move(invalidate)), m_material(m_invalidate) {}

OverflowSurface::~OverflowSurface() {
    HRESULT hr = Restore();
    if (FAILED(hr))
        Log(L"Cannot restore tray overflow", hr);
}

HRESULT OverflowSurface::ObserveWindow() {
    if (!m_observing) {
        HRESULT hr = m_size.Attach(m_background, m_invalidate);
        if (FAILED(hr))
            return hr;
        m_observing = true;
    }
    if (!m_window) {
        HWND window = OverflowWindow();
        if (!window)
            return S_FALSE;
        if (!SetWindowSubclass(window, WindowProc, reinterpret_cast<UINT_PTR>(this),
                               reinterpret_cast<DWORD_PTR>(this)))
            return E_FAIL;
        m_window = window;
    }
    return S_OK;
}

HRESULT OverflowSurface::Apply(const Settings& settings) {
    HRESULT hr = ObserveWindow();
    if (FAILED(hr))
        return hr;
    if (!m_window || !IsWindowVisible(m_window) || IsIconic(m_window)) {
        m_failed = false;
        hr = ReleaseMaterial();
        return FAILED(hr) ? hr : SetBackground(settings.cornerRadius, false);
    }
    if (!m_liquid) {
        hr = SetBackground(settings.cornerRadius, false);
        if (FAILED(hr))
            return hr;
    }
    if (m_failed)
        return S_OK;
    ElementBounds bounds;
    hr = m_background.Bounds(bounds);
    if (FAILED(hr) || bounds.width <= 0 || bounds.height <= 0)
        return hr;
    ComPtr<IInspectable> background;
    hr = m_background.Resolve(IID_PPV_ARGS(background.GetAddressOf()));
    if (FAILED(hr))
        return hr;
    double radius = std::min({settings.cornerRadius, bounds.width / 2, bounds.height / 2});
    material::win32::SurfacePlacement placement{m_window,     bounds.x,      bounds.y,
                                                bounds.width, bounds.height, radius};
    auto style = material::PopupStyle();
    hr = m_material.Apply(background.Get(), placement, style,
                          MaterialSurface::PositionSource{background.Get()});
    if (FAILED(hr)) {
        m_failed = true;
        Log(L"Cannot attach overflow glass; keeping glass tint", hr);
        hr = ReleaseMaterial();
        return FAILED(hr) ? hr : SetBackground(radius, false);
    }
    return SetBackground(radius, hr == S_OK);
}

HRESULT OverflowSurface::SetBackground(double radius, bool liquid) {
    HRESULT hr = m_properties.Ensure(
        m_background, L"Border.Background",
        liquid ? L"<SolidColorBrush Color=\"#00000000\"/>" : GlassTintMarkup(material::GlassStyle{}), true);
    if (SUCCEEDED(hr))
        hr = m_properties.Ensure(m_background, L"Border.BorderBrush", L"Transparent");
    if (SUCCEEDED(hr))
        hr = m_properties.Ensure(m_background, L"Border.CornerRadius", std::to_wstring(radius));
    if (SUCCEEDED(hr)) {
        if (liquid != m_liquid)
            Log(liquid ? L"Tray overflow GPU glass ready" : L"Tray overflow using fallback tint");
        m_liquid = liquid;
    }
    return hr;
}

HRESULT OverflowSurface::ReleaseMaterial() {
    HRESULT hr = m_material.Restore();
    m_liquid = false;
    return hr == ElementExpired ? S_OK : hr;
}

HRESULT OverflowSurface::Restore() {
    m_size.Reset();
    m_observing = false;
    if (m_window) {
        RemoveWindowSubclass(m_window, WindowProc, reinterpret_cast<UINT_PTR>(this));
        m_window = nullptr;
    }
    m_failed = false;
    HRESULT hr = ReleaseMaterial();
    HRESULT properties = m_properties.RestoreAll();
    return FAILED(hr) ? hr : properties;
}

LRESULT CALLBACK OverflowSurface::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                             UINT_PTR subclass, DWORD_PTR data) {
    auto* self = reinterpret_cast<OverflowSurface*>(data);
    LRESULT result = DefSubclassProc(window, message, wParam, lParam);
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(window, WindowProc, subclass);
        self->m_window = nullptr;
    }
    if (message == WM_SHOWWINDOW || message == WM_WINDOWPOSCHANGED || message == WM_DPICHANGED ||
        message == WM_NCDESTROY) {
        try {
            if (self->m_invalidate)
                self->m_invalidate();
        } catch (...) {
            Log(L"Cannot update overflow glass", E_FAIL);
        }
    }
    return result;
}

} // namespace glass
