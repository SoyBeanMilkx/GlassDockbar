#include "QuickSettings.h"
#include "module/xaml/XamlHost.h"
#include "utils/Logging.h"
#include "window/PopupAnchor.h"
#include <cmath>
#include <commctrl.h>
#include <unordered_set>

namespace glass {
namespace {

std::wstring BackgroundProperty(const ElementInfo& info, const ElementRegistry& elements) {
    ElementInfo parent;
    elements.Get(info.parent).Describe(parent);
    if (info.type == L"Windows.UI.Xaml.Controls.Border" &&
        (info.name == L"RootGridBorder" || parent.name == L"L1Grid" || parent.name == L"PageContent"))
        return L"Border.Background";
    if (info.type == L"Windows.UI.Xaml.Controls.Grid" &&
        (info.name == L"FullScreenPageRoot" || info.name == L"MediaTransportControlsRoot" ||
         info.name == L"FooterGrid"))
        return L"Grid.Background";
    if (info.type == L"Windows.UI.Xaml.Controls.ContentPresenter" &&
        (info.name == L"PageContent" || info.name == L"PageHeader"))
        return L"ContentPresenter.Background";
    return {};
}

} // namespace

bool QuickSettings::IsRootType(std::wstring_view type) {
    return type == L"ControlCenter.ControlCenterPage" ||
           type == L"QuickActions.ControlCenter.AccessibleWindow";
}

QuickSettings::QuickSettings(ElementRegistry& elements, std::function<void()> invalidate)
    : m_elements(elements), m_invalidate(std::move(invalidate)) {
    m_subscription = elements.Subscribe([this](auto change, const auto& element) {
        if (change != ElementChange::Removing)
            return;
        m_properties.Retire(element);
        auto found = m_surfaces.find(element.Id());
        if (found != m_surfaces.end() && found->second)
            found->second->Retire(element);
    });
}

QuickSettings::~QuickSettings() {
    m_elements.Unsubscribe(m_subscription);
    HRESULT hr = Restore();
    if (FAILED(hr))
        Log(L"Cannot restore quick settings", hr);
}

HRESULT QuickSettings::Attach(const Element& page) {
    XamlHost xaml;
    HRESULT hr = ResolveXamlHost(m_elements, page, xaml);
    if (hr != S_OK)
        return hr;
    m_island = xaml.island;
    HWND host = xaml.window;
    wchar_t type[64]{};
    GetClassNameW(host, type, std::size(type));
    if (wcscmp(type, L"ControlCenterWindow") && wcscmp(type, L"Windows.UI.Core.CoreWindow"))
        return S_FALSE;
    if (GetWindowThreadProcessId(host, nullptr) != GetCurrentThreadId())
        return E_UNEXPECTED;
    if (!SetWindowSubclass(host, WindowProc, reinterpret_cast<UINT_PTR>(this),
                           reinterpret_cast<DWORD_PTR>(this)))
        return E_FAIL;
    m_window = host;
    m_page = page;
    GetWindowRect(host, &m_native);
    m_monitor = MonitorFromWindow(host, MONITOR_DEFAULTTONEAREST);
    Log(L"Quick settings host attached: " + std::wstring(type));
    return m_size.Attach(page, m_invalidate);
}

void QuickSettings::MeasureAnchor() {
    auto roots = m_elements.Find({L"Windows.UI.Xaml.Controls.Grid", L"RootGrid", m_page.Id()});
    m_layoutRoot = {};
    for (auto& element : roots) {
        ElementInfo info;
        if (SUCCEEDED(element.Describe(info)) && info.parent == m_page.Id()) {
            m_layoutRoot = element;
            break;
        }
    }
    auto panels = m_elements.Find({L"Windows.UI.Xaml.Controls.Grid", L"ControlCenterRegion", m_page.Id()});
    ElementBounds local, page;
    if (!m_layoutRoot.Id() || panels.empty() || FAILED(panels.front().Bounds(local, m_layoutRoot)) ||
        FAILED(m_page.Bounds(page)) || local.width <= 0 || local.height <= 0)
        return;
    RECT client{};
    POINT origin{};
    GetClientRect(m_window, &client);
    MapWindowPoints(m_island, m_window, &origin, 1);
    double scale = GetDpiForWindow(m_window) / 96.0;
    m_left = origin.x + static_cast<int>(std::lround((page.x + local.x) * scale));
    m_bottom =
        client.bottom - origin.y - static_cast<int>(std::lround((page.y + local.y + local.height) * scale));
    m_panel = {static_cast<LONG>(std::lround(local.width * scale)),
               static_cast<LONG>(std::lround(local.height * scale))};
    m_measured = true;
}

bool QuickSettings::Position(WINDOWPOS& position) {
    if (!m_measured || m_positioning)
        return false;
    auto previous = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto anchor = window::PopupAnchor::Read(m_monitor);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    RECT rect{}, client{};
    POINT origin{};
    bool ready = anchor && GetMonitorInfoW(m_monitor, &monitor) && GetWindowRect(m_window, &rect) &&
                 GetClientRect(m_window, &client) && ClientToScreen(m_window, &origin);
    if (ready) {
        int height = position.flags & SWP_NOSIZE ? rect.bottom - rect.top : position.cy;
        int bottomFrame = rect.bottom - origin.y - client.bottom;
        int gap = MulDiv(8, GetDpiForWindow(m_window), 96);
        POINT target = window::PlaceAbove(*anchor, m_panel, monitor.rcWork, gap);
        position.x = target.x - m_left - (origin.x - rect.left);
        position.y = target.y + m_panel.cy - height + bottomFrame + m_bottom;
        position.flags &= ~SWP_NOMOVE;
    }
    SetThreadDpiAwarenessContext(previous);
    return ready;
}

void QuickSettings::Reposition() {
    if (!m_window || !IsWindowVisible(m_window))
        return;
    WINDOWPOS position{m_window, nullptr, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSIZE};
    RECT current{};
    if (!Position(position) || !GetWindowRect(m_window, &current) ||
        (position.x == current.left && position.y == current.top))
        return;
    m_positioning = true;
    SetWindowPos(m_window, nullptr, position.x, position.y, 0, 0, position.flags);
    m_positioning = false;
}

HRESULT QuickSettings::Apply(const Settings& settings) {
    HRESULT retired = m_properties.RestoreRetired();
    if (FAILED(retired))
        return retired;
    auto pages = m_elements.Find({L"ControlCenter.ControlCenterPage", L""});
    if (pages.empty())
        return Restore();
    if (m_page.Id() != pages.front().Id() || !m_window) {
        HRESULT hr = Restore();
        if (SUCCEEDED(hr))
            hr = Attach(pages.front());
        if (hr != S_OK)
            return hr;
    }
    MeasureAnchor();
    Reposition();
    std::unordered_set<ElementId> active;
    HRESULT result = S_OK;
    for (const auto& element : m_elements.Find({L"", L"", m_page.Id()})) {
        ElementInfo info;
        if (FAILED(element.Describe(info)))
            continue;
        auto background = BackgroundProperty(info, m_elements);
        if (!background.empty()) {
            HRESULT hr = m_properties.Ensure(element, background, L"Transparent");
            if (SUCCEEDED(hr) && info.name == L"RootGridBorder")
                hr = m_properties.Ensure(element, L"Border.BorderBrush", L"Transparent");
            if (FAILED(hr))
                result = hr;
        }
        if (info.type != L"Windows.UI.Xaml.Controls.Grid" ||
            (info.name != L"ControlCenterRegion" && info.name != L"MediaTransportControlsRegion"))
            continue;
        active.insert(info.id);
        auto& surface = m_surfaces[info.id];
        if (!surface)
            surface = std::make_unique<PopupGlass>(element, m_invalidate);
        ElementBounds local, page;
        HRESULT hr = m_layoutRoot.Id() ? element.Bounds(local, m_layoutRoot) : E_PENDING;
        if (SUCCEEDED(hr))
            hr = m_page.Bounds(page);
        if (SUCCEEDED(hr)) {
            // Anchor by layout; the material follows the animated element separately.
            local.x += page.x;
            local.y += page.y;
            hr = surface->Apply(m_window, m_island, settings.cornerRadius, local);
        }
        if (FAILED(hr))
            result = hr;
    }
    std::erase_if(m_surfaces, [&](auto& entry) { return !active.contains(entry.first); });
    return result;
}

HRESULT QuickSettings::Restore() {
    m_size.Reset();
    decltype(m_surfaces) retired;
    retired.swap(m_surfaces);
    retired.clear();
    HRESULT hr = m_properties.RestoreAll();
    if (m_window) {
        RemoveWindowSubclass(m_window, WindowProc, reinterpret_cast<UINT_PTR>(this));
        if (m_measured)
            SetWindowPos(m_window, nullptr, m_native.left, m_native.top, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    m_window = m_island = nullptr;
    m_page = {};
    m_layoutRoot = {};
    m_measured = false;
    return hr;
}

LRESULT CALLBACK QuickSettings::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                           UINT_PTR subclass, DWORD_PTR data) {
    auto* self = reinterpret_cast<QuickSettings*>(data);
    if (message == WM_WINDOWPOSCHANGING) {
        LRESULT result = DefSubclassProc(window, message, wParam, lParam);
        if (self->m_positioning)
            return result;
        auto& position = *reinterpret_cast<WINDOWPOS*>(lParam);
        if (!(position.flags & SWP_NOMOVE)) {
            RECT native{position.x, position.y, position.x + 1, position.y + 1};
            self->m_monitor = MonitorFromRect(&native, MONITOR_DEFAULTTONEAREST);
            self->m_native = native;
        }
        if (!(position.flags & SWP_NOMOVE) || (position.flags & SWP_SHOWWINDOW))
            self->Position(position);
        return result;
    }
    LRESULT result = DefSubclassProc(window, message, wParam, lParam);
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(window, WindowProc, subclass);
        self->m_window = nullptr;
    }
    if (message == WM_WINDOWPOSCHANGED || message == WM_SHOWWINDOW || message == WM_DPICHANGED ||
        message == WM_NCDESTROY) {
        try {
            self->m_invalidate();
        } catch (...) {
            Log(L"Cannot update quick settings", E_FAIL);
        }
    }
    return result;
}

} // namespace glass
