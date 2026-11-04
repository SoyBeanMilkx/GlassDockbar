#include "QuickSettings.h"
#include "material/Appearance.h"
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
    : m_elements(elements), m_invalidate(std::move(invalidate)), m_placement(m_invalidate) {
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
    Log(L"Quick settings host attached: " + std::wstring(type));
    return m_size.Attach(page, m_invalidate);
}

void QuickSettings::MeasureAnchor() {
    m_bounds = {};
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
    ElementBounds local;
    if (!m_layoutRoot.Id() || panels.empty() || FAILED(m_elements.LayoutBounds(panels.front(), local)) ||
        local.width <= 0 || local.height <= 0)
        return;
    m_bounds = local;
    for (const auto& media :
         m_elements.Find({L"Windows.UI.Xaml.Controls.Grid", L"MediaTransportControlsRegion", m_page.Id()})) {
        ElementBounds area;
        if (SUCCEEDED(m_elements.LayoutBounds(media, area)) && area.height > 0) {
            double top = std::min(m_bounds.y, area.y);
            double bottom = std::max(m_bounds.y + m_bounds.height, area.y + area.height);
            m_bounds.y = top;
            m_bounds.height = bottom - top;
        }
    }
}
HRESULT QuickSettings::Apply(const Settings&, bool glass) {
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
    HRESULT placement = m_placement.Apply({m_window, m_island}, m_layoutRoot, m_bounds, true);
    if (FAILED(placement))
        return placement;
    if (!glass) {
        m_surfaces.clear();
        return m_properties.RestoreAll();
    }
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
            if (SUCCEEDED(hr) && info.name == L"RootGridBorder")
                hr = m_properties.Ensure(
                    element, L"Border.CornerRadius",
                    std::to_wstring(material::CornerRadius(SurfaceCorner::QuickSettings)));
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
        ElementBounds local;
        HRESULT hr = m_elements.LayoutBounds(element, local);
        if (SUCCEEDED(hr)) {
            // Anchor by layout; the material follows the animated element separately.
            hr = surface->Apply(m_window, m_island, material::CornerRadius(SurfaceCorner::QuickSettings),
                                local, material::PopupStyle(GlassComponent::QuickSettings));
        }
        if (FAILED(hr))
            result = hr;
    }
    std::erase_if(m_surfaces, [&](auto& entry) { return !active.contains(entry.first); });
    return result;
}

HRESULT QuickSettings::Restore() {
    HRESULT placement = m_placement.Restore();
    m_size.Reset();
    decltype(m_surfaces) retired;
    retired.swap(m_surfaces);
    retired.clear();
    HRESULT hr = m_properties.RestoreAll();
    if (m_window) {
        RemoveWindowSubclass(m_window, WindowProc, reinterpret_cast<UINT_PTR>(this));
    }
    m_window = m_island = nullptr;
    m_page = {};
    m_layoutRoot = {};
    m_bounds = {};
    return FAILED(placement) ? placement : hr;
}

LRESULT CALLBACK QuickSettings::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                           UINT_PTR subclass, DWORD_PTR data) {
    auto* self = reinterpret_cast<QuickSettings*>(data);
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
