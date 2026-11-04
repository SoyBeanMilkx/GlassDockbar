#pragma once
#include "module/elements/ElementRegistry.h"
#include "module/xaml/PopupGlass.h"
#include "module/xaml/PopupPlacement.h"
#include <Settings.h>
#include <unordered_map>

namespace glass {

class QuickSettings {
public:
    QuickSettings(ElementRegistry& elements, std::function<void()> invalidate);
    ~QuickSettings();
    static bool IsRootType(std::wstring_view type);
    HRESULT Apply(const Settings& settings, bool glass = true);
    HRESULT Restore();
    unsigned Count() const {
        return m_page.Id() ? 1 : 0;
    }

private:
    HRESULT Attach(const Element& page);
    void MeasureAnchor();
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                       UINT_PTR subclass, DWORD_PTR data);
    ElementRegistry& m_elements;
    std::function<void()> m_invalidate;
    PopupPlacement m_placement;
    Element m_page;
    Element m_layoutRoot;
    PropertyStore m_properties;
    SizeObserver m_size;
    std::unordered_map<ElementId, std::unique_ptr<PopupGlass>> m_surfaces;
    HWND m_window = nullptr;
    HWND m_island = nullptr;
    ElementBounds m_bounds{};
    std::uint64_t m_subscription = 0;
};

} // namespace glass
