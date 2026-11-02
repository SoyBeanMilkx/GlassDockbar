#include "ExplorerWindow.h"
#include "NativeBackground.h"
#include "NativeIsland.h"
#include "UiMetrics.h"
#include "XamlBackground.h"
#include <ExplorerProtocol.h>
#include "material/win32/WindowSurface.h"
#include "utils/Logging.h"
#include "window/WindowFrame.h"
#include <atomic>
#include <commctrl.h>
#include <dwmapi.h>

namespace glass::explorer {
namespace {

class ExplorerWindow {
public:
    explicit ExplorerWindow(HWND window) : m_window(window) {}
    ~ExplorerWindow() {
        m_stopping = true;
        if (m_connected)
            DisconnectXaml();
        UnbindNativeBackground(m_window);
        ConfigureNativeIslands(m_window, false);
        m_frame.Reset();
        m_surface.Stop();
        RemoveWindowSubclass(m_window, Procedure, reinterpret_cast<UINT_PTR>(this));
        RemovePropW(m_window, WindowProperty);
        RedrawWindow(m_window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }

    HRESULT Start() {
        if (!SetPropW(m_window, WindowProperty, this) ||
            !SetWindowSubclass(m_window, Procedure, reinterpret_cast<UINT_PTR>(this),
                               reinterpret_cast<DWORD_PTR>(this))) {
            return HRESULT_FROM_WIN32(GetLastError());
        }
        HRESULT hr = m_frame.Attach(m_window);
        material::win32::SurfacePlacement placement;
        if (SUCCEEDED(hr))
            hr = Placement(placement);
        if (hr != S_OK)
            return FAILED(hr) ? hr : E_INVALIDARG;
        auto pending = m_pending;
        HWND window = m_window;
        m_style = Style();
        hr = m_surface.Start(placement, m_style, [window, pending] {
            if (!pending->exchange(true) && !PostMessageW(window, FrameMessage, 0, 0))
                pending->store(false);
        });
        if (SUCCEEDED(hr)) {
            HMODULE module = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&Procedure), &module);
            ConnectXaml(module);
            m_connected = true;
        }
        return hr;
    }

private:
    HRESULT Placement(material::win32::SurfacePlacement& placement) const {
        if (IsIconic(m_window))
            return S_FALSE;
        window::FrameGeometry geometry;
        HRESULT hr = m_frame.Geometry(geometry);
        POINT origin{};
        UINT dpi = GetDpiForWindow(m_window);
        if (hr != S_OK)
            return hr;
        if (!dpi || !ClientToScreen(m_window, &origin))
            return E_FAIL;
        double scale = dpi / 96.0;
        const auto& bounds = geometry.bounds;
        placement = {m_window,
                     (bounds.left - origin.x) / scale,
                     (bounds.top - origin.y) / scale,
                     (bounds.right - bounds.left) / scale,
                     (bounds.bottom - bounds.top) / scale,
                     geometry.radius};
        return S_OK;
    }

    material::GlassStyle Style() const {
        BOOL dark = FALSE;
        DwmGetWindowAttribute(m_window, 20, &dark, sizeof(dark));
        material::GlassStyle style;
        style.blurRadius = 12;
        style.tint = dark ? std::array<float, 4>{0.08f, 0.09f, 0.12f, 0.08f}
                          : std::array<float, 4>{0.93f, 0.96f, 1.0f, 0.08f};
        style.refractionHeight = 64;
        style.refractionAmount = -64;
        style.innerShadow = 0.18f;
        style.rimGlow = 0;
        style.specular = 0;
        style.specularPower = 8;
        return style;
    }

    HRESULT UpdatePlacement() {
        UiTiming timing(UiWork::Placement);
        material::win32::SurfacePlacement placement;
        HRESULT hr = Placement(placement);
        if (hr == S_OK)
            hr = m_surface.Update(placement, m_style);
        m_surface.Show(m_active);
        return hr;
    }

    void Refresh(bool treeChanged = false) {
        if (m_updating || m_stopping)
            return;
        UiTiming timing(UiWork::Refresh);
        m_updating = true;
        struct Reset {
            bool& value;
            ~Reset() {
                value = false;
            }
        } reset{m_updating};
        m_style = Style();
        HRESULT hr = UpdatePlacement();
        HRESULT status = FAILED(hr) ? hr : m_surface.Status();
        bool active = status == S_OK || (m_active && status == S_FALSE);
        if (active) {
            HRESULT configured = BindNativeBackground(m_window, m_style.tint[0] < 0.5f);
            if (SUCCEEDED(configured))
                configured = m_frame.Enable(true);
            if (FAILED(configured)) {
                active = false;
                status = configured;
            }
        }
        if (!active) {
            m_frame.Enable(false);
            UnbindNativeBackground(m_window);
        }
        bool changed = active != m_active;
        m_active = active;
        UpdateXamlBackground(active);
        if (changed || treeChanged)
            ConfigureNativeIslands(m_window, active);
        m_surface.Show(active);
        if (status != m_last) {
            Log(L"Explorer liquid glass status", status);
            m_last = status;
        }
        if (changed) {
            ++m_repaints;
            RedrawWindow(m_window, nullptr, nullptr,
                         RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        }
    }

    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                      DWORD_PTR data) noexcept {
        auto* self = reinterpret_cast<ExplorerWindow*>(data);
        LRESULT result = 0;
        bool dispatched = false;
        try {
            if (self->m_stopping)
                return DefSubclassProc(window, message, wParam, lParam);
            if (message == ControlMessage()) {
                if (wParam == ProfileStart || wParam == ProfileStop) {
                    ProfileUi(wParam == ProfileStart);
                    return S_OK;
                }
                if (wParam == Inspect) {
                    InspectXamlBackground();
                    return S_OK;
                }
                if (wParam == Disable) {
                    delete self;
                    return S_OK;
                }
                auto stats = self->m_surface.Stats();
                switch (wParam) {
                case Frames:
                    return stats.frames;
                case CpuMicros:
                    return stats.cpuMicros;
                case Captures:
                    return stats.captures;
                case Repaints:
                    return self->m_repaints;
                case Updates:
                    return stats.updates;
                case FirstFrameMicros:
                    return stats.firstFrameMicros;
                case SubmitMicros:
                    return stats.submitMicros;
                case PresentMicros:
                    return stats.presentMicros;
                case GeometryUpdates:
                    return stats.geometryUpdates;
                case BufferResizes:
                    return stats.bufferResizes;
                case BackdropResizes:
                    return stats.backdropResizes;
                }
                return S_OK;
            }
            if (message == WM_NCDESTROY) {
                delete self;
                return DefSubclassProc(window, message, wParam, lParam);
            }
            if (message == FrameMessage) {
                self->m_pending->store(false);
                self->Refresh(true);
                return 0;
            }
            // Follow the new HWND bounds before native layout spends a frame rebuilding its children.
            if (message == WM_WINDOWPOSCHANGED && !self->m_updating)
                self->UpdatePlacement();
            {
                UiTiming timing(UiWork::Layout, message == WM_WINDOWPOSCHANGED);
                result = DefSubclassProc(window, message, wParam, lParam);
            }
            dispatched = true;
            if (message == WM_DPICHANGED || message == WM_THEMECHANGED || message == WM_NCACTIVATE ||
                message == WM_DWMCOMPOSITIONCHANGED)
                self->Refresh();
            return result;
        } catch (...) {
            Log(L"Explorer window update failed", E_FAIL);
            return dispatched ? result : DefSubclassProc(window, message, wParam, lParam);
        }
    }

    HWND m_window;
    window::WindowFrame m_frame;
    material::win32::WindowSurface m_surface;
    material::GlassStyle m_style;
    std::shared_ptr<std::atomic<bool>> m_pending = std::make_shared<std::atomic<bool>>(false);
    HRESULT m_last = S_FALSE;
    bool m_connected = false;
    bool m_active = false;
    bool m_stopping = false, m_updating = false;
    unsigned m_repaints = 0;
};

}

bool IsExplorerWindow(HWND window) {
    wchar_t type[64]{};
    GetClassNameW(window, type, std::size(type));
    return !wcscmp(type, L"CabinetWClass");
}

HRESULT ConfigureWindow(HWND window, bool enabled) {
    if (!IsExplorerWindow(window) || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId())
        return E_INVALIDARG;
    if (GetPropW(window, WindowProperty))
        return S_OK;
    if (!enabled)
        return S_OK;
    HRESULT hr = InstallNativeBackground();
    if (FAILED(hr))
        return hr;
    auto state = std::make_unique<ExplorerWindow>(window);
    hr = state->Start();
    if (SUCCEEDED(hr))
        state.release();
    return hr;
}

}
