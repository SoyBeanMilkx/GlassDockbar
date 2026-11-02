#pragma once
#include "module/elements/ElementRegistry.h"
#include "module/xaml/PopupGlass.h"
#include <Settings.h>
#include <unordered_map>

namespace glass {

class QuickSettings {
public:
    QuickSettings(ElementRegistry& elements, std::function<void()> invalidate);
    ~QuickSettings();
    static bool IsRootType(std::wstring_view type);
    HRESULT Apply(const Settings& settings);
    HRESULT Restore();
    unsigned Count() const { return m_page.Id() ? 1 : 0; }

private:
    HRESULT Attach(const Element& page);
    void MeasureAnchor();
    bool Position(WINDOWPOS& position);
    void Reposition();
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                       UINT_PTR subclass, DWORD_PTR data);
    ElementRegistry& m_elements;
    std::function<void()> m_invalidate;
    Element m_page;
    Element m_layoutRoot;
    PropertyStore m_properties;
    SizeObserver m_size;
    std::unordered_map<ElementId, std::unique_ptr<PopupGlass>> m_surfaces;
    HWND m_window = nullptr;
    HWND m_island = nullptr;
    HMONITOR m_monitor = nullptr;
    RECT m_native{};
    SIZE m_panel{};
    int m_left = 0;
    int m_bottom = 0;
    bool m_positioning = false;
    bool m_measured = false;
    std::uint64_t m_subscription = 0;
};

} // namespace glass
