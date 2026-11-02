#include "NotificationCenter.h"
#include "utils/Logging.h"
#include <commctrl.h>
#include <unordered_set>

namespace glass {
namespace {

std::wstring BackgroundProperty(const ElementInfo& info) {
    if (info.type == L"Windows.UI.Xaml.Controls.ScrollViewer" &&
        (info.name == L"CalendarControlScrollViewer" || info.name == L"ListContent"))
        return L"Control.Background";
    if (info.type == L"Windows.UI.Xaml.Controls.Border" && info.name == L"CalendarHeaderMinimizedOverlay")
        return L"Border.Background";
    if (info.type == L"Windows.UI.Xaml.Controls.Grid" && info.name == L"FocusGrid")
        return L"Grid.Background";
    return {};
}

}

bool NotificationCenter::IsRootType(std::wstring_view type) {
    return type == L"ActionCenter.NotificationCenterPage";
}

NotificationCenter::NotificationCenter(ElementRegistry& elements, std::function<void()> invalidate)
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

NotificationCenter::~NotificationCenter() {
    m_elements.Unsubscribe(m_subscription);
    HRESULT hr = Restore();
    if (FAILED(hr))
        Log(L"Cannot restore notification center", hr);
}

HRESULT NotificationCenter::Attach(const Element& page) {
    HRESULT hr = ResolveXamlHost(m_elements, page, m_host);
    if (hr != S_OK)
        return hr;
    if (!SetWindowSubclass(m_host.window, WindowProc, reinterpret_cast<UINT_PTR>(this),
                           reinterpret_cast<DWORD_PTR>(this)))
        return E_FAIL;
    m_page = page;
    Log(L"Notification center host attached");
    return m_size.Attach(page, m_invalidate);
}

HRESULT NotificationCenter::Apply(const Settings& settings) {
    HRESULT result = m_properties.RestoreRetired();
    if (FAILED(result))
        return result;
    auto pages = m_elements.Find({L"ActionCenter.NotificationCenterPage", L""});
    if (pages.empty())
        return Restore();
    if (m_page.Id() != pages.front().Id() || !m_host.window) {
        result = Restore();
        if (SUCCEEDED(result))
            result = Attach(pages.front());
        if (result != S_OK)
            return result;
    }
    Element root;
    for (const auto& child : m_elements.Children(m_page.Id())) {
        ElementInfo info;
        if (SUCCEEDED(child.Describe(info)) && info.name == L"RootGrid") {
            root = child;
            break;
        }
    }
    std::unordered_set<ElementId> active;
    for (const auto& element : m_elements.Find({L"", L"", m_page.Id()})) {
        ElementInfo info;
        if (FAILED(element.Describe(info)))
            continue;
        auto property = BackgroundProperty(info);
        if (!property.empty()) {
            HRESULT hr = m_properties.Ensure(element, property, L"Transparent");
            if (FAILED(hr))
                result = hr;
        }
        if (info.type != L"Windows.UI.Xaml.Controls.Grid" ||
            (info.name != L"NotificationCenterGrid" && info.name != L"CalendarCenterGrid"))
            continue;
        active.insert(info.id);
        auto& surface = m_surfaces[info.id];
        if (!surface)
            surface = std::make_unique<PopupGlass>(element, m_invalidate);
        ElementBounds local, page;
        HRESULT hr = root.Id() ? element.Bounds(local, root) : E_PENDING;
        if (SUCCEEDED(hr))
            hr = m_page.Bounds(page);
        if (SUCCEEDED(hr)) {
            local.x += page.x;
            local.y += page.y;
            hr = surface->Apply(m_host.window, m_host.island, settings.cornerRadius, local);
        }
        if (FAILED(hr))
            result = hr;
    }
    std::erase_if(m_surfaces, [&](auto& entry) { return !active.contains(entry.first); });
    return result;
}

HRESULT NotificationCenter::Restore() {
    m_size.Reset();
    decltype(m_surfaces) retired;
    retired.swap(m_surfaces);
    retired.clear();
    HRESULT hr = m_properties.RestoreAll();
    if (m_host.window)
        RemoveWindowSubclass(m_host.window, WindowProc, reinterpret_cast<UINT_PTR>(this));
    m_host = {};
    m_page = {};
    return hr;
}

LRESULT CALLBACK NotificationCenter::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                                UINT_PTR subclass, DWORD_PTR data) {
    auto* self = reinterpret_cast<NotificationCenter*>(data);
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
            Log(L"Cannot update notification center", E_FAIL);
        }
    }
    return result;
}

}
