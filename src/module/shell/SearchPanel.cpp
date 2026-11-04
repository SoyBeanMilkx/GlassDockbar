#include "SearchPanel.h"
#include "material/Appearance.h"
#include "material/SurfaceStyle.h"
#include "utils/Logging.h"
#include <commctrl.h>

namespace glass {
namespace {
constexpr wchar_t SearchCss[] = LR"(
html, body, #root, #qfContainer, #qfPreviewPane, .suggsListContainer,
.suggsList, .suggContainer, .groupContainer, #scopesHeader, .scope-with-background,
.leftPaneZIsuggestions, .scopes-list, .groupHeader {
    background-color: transparent !important;
}
.previewContainer, div[data-region="TopApps"] .suggestion {
    background-color: rgba(255,255,255,.08) !important;
    background-image: none !important;
}
.suggestion:hover, .suggestion.selectable:hover {
    background-color: rgba(128,128,128,.12) !important;
}
.suggestion[aria-selected="true"] {
    background-color: rgba(128,128,128,.20) !important;
}
)";
}

bool SearchPanel::IsRootType(std::wstring_view type) {
    return type == L"Cortana.UI.Views.TaskbarSearchPage";
}

SearchPanel::SearchPanel(ElementRegistry& elements, std::function<void()> invalidate)
    : m_elements(elements), m_invalidate(std::move(invalidate)), m_placement(m_invalidate) {
    m_subscription = elements.Subscribe([this](auto change, const auto& element) {
        if (change != ElementChange::Removing)
            return;
        m_properties.Retire(element);
        if (m_surface && element.Id() == m_panel.Id())
            m_surface->Retire(element);
        m_web.erase(element.Id());
        m_checked.erase(element.Id());
    });
}

SearchPanel::~SearchPanel() {
    m_elements.Unsubscribe(m_subscription);
    HRESULT hr = Restore();
    if (FAILED(hr))
        Log(L"Cannot restore search panel", hr);
}

HRESULT SearchPanel::Attach(const Element& page, const Element& panel) {
    HRESULT hr = ResolveXamlHost(m_elements, page, m_host);
    if (hr != S_OK)
        return hr;
    if (!SetWindowSubclass(m_host.window, WindowProc, reinterpret_cast<UINT_PTR>(this),
                           reinterpret_cast<DWORD_PTR>(this)))
        return E_FAIL;
    m_panel = panel;
    m_surface = std::make_unique<PopupGlass>(panel, m_invalidate);
    Log(L"Search panel host attached");
    return S_OK;
}

HRESULT SearchPanel::ApplyWeb(const Element& page) {
    for (const auto& element : m_elements.Find({L"", L"", page.Id()})) {
        if (m_checked.contains(element.Id()))
            continue;
        ComPtr<IInspectable> object;
        if (FAILED(element.Resolve(IID_PPV_ARGS(object.GetAddressOf()))))
            continue;
        if (!WebViewStyle::Supports(object.Get())) {
            m_checked.insert(element.Id());
            continue;
        }
        auto style = std::make_unique<WebViewStyle>();
        HRESULT hr = style->Attach(object.Get(), SearchCss);
        Log(L"Search web background attached", hr);
        if (FAILED(hr))
            return hr;
        m_web.emplace(element.Id(), std::move(style));
        m_checked.insert(element.Id());
    }
    return S_OK;
}

HRESULT SearchPanel::Apply(const Settings&, bool glass) {
    HRESULT hr = m_properties.RestoreRetired();
    if (FAILED(hr))
        return hr;
    auto pages = m_elements.Find({L"Cortana.UI.Views.TaskbarSearchPage", L""});
    if (pages.empty())
        return Restore();
    const auto& page = pages.front();
    auto panels = m_elements.Find({L"Windows.UI.Xaml.Controls.Grid", L"OuterBorderGrid", page.Id()});
    if (panels.empty())
        return Restore();
    if (m_panel.Id() != panels.front().Id() || !m_host.window) {
        hr = Restore();
        if (SUCCEEDED(hr))
            hr = Attach(page, panels.front());
        if (hr != S_OK)
            return hr;
    }
    ElementBounds bounds;
    hr = m_elements.LayoutBounds(m_panel, bounds);
    if (SUCCEEDED(hr))
        hr = m_placement.Apply(m_host, m_panel, bounds);
    if (FAILED(hr))
        return hr;
    if (!glass) {
        m_surface->Restore();
        return m_properties.RestoreAll();
    }
    auto style = material::ShellStyle(GlassComponent::Start);
    double radius = material::CornerRadius(SurfaceCorner::Start);
    hr = m_surface->Apply(m_host.window, m_host.island, radius, bounds, style);
    if (FAILED(hr))
        return hr;
    for (const auto& name : {L"AppBorder", L"AccentAppBorder", L"LayerBorder", L"AccentLayerBorder"}) {
        for (const auto& border : m_elements.Find({L"Windows.UI.Xaml.Controls.Border", name, m_panel.Id()})) {
            hr = m_properties.Ensure(border, L"Border.Background", L"Transparent");
            if (SUCCEEDED(hr))
                hr = m_properties.Ensure(border, L"Border.BorderBrush", L"Transparent");
            if (SUCCEEDED(hr))
                hr = m_properties.Ensure(border, L"Border.CornerRadius", std::to_wstring(radius));
            if (FAILED(hr))
                return hr;
        }
    }
    for (const auto& name : {L"BorderGrid", L"QueryFormulationRoot", L"WebViewGrid"}) {
        for (const auto& grid : m_elements.Find({L"Windows.UI.Xaml.Controls.Grid", name, page.Id()})) {
            hr = m_properties.Ensure(grid, L"Grid.Background", L"Transparent");
            if (FAILED(hr))
                return hr;
        }
    }
    return ApplyWeb(page);
}

HRESULT SearchPanel::Restore() {
    HRESULT result = m_placement.Restore();
    for (auto& [id, web] : m_web) {
        HRESULT hr = web->Restore();
        if (FAILED(hr))
            result = hr;
    }
    m_web.clear();
    m_checked.clear();
    m_surface.reset();
    HRESULT hr = m_properties.RestoreAll();
    if (FAILED(hr))
        result = hr;
    if (m_host.window)
        RemoveWindowSubclass(m_host.window, WindowProc, reinterpret_cast<UINT_PTR>(this));
    m_host = {};
    m_panel = {};
    return result;
}

LRESULT CALLBACK SearchPanel::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                         UINT_PTR subclass, DWORD_PTR data) {
    auto* self = reinterpret_cast<SearchPanel*>(data);
    LRESULT result = DefSubclassProc(window, message, wParam, lParam);
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(window, WindowProc, subclass);
        self->m_host = {};
    }
    if (message == WM_SHOWWINDOW || message == WM_WINDOWPOSCHANGED || message == WM_DPICHANGED ||
        message == WM_NCDESTROY) {
        try {
            self->m_invalidate();
        } catch (...) {
            Log(L"Cannot update search panel", E_FAIL);
        }
    }
    return result;
}

}
