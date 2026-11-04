#pragma once
#include "module/xaml/PopupGlass.h"
#include "module/xaml/PopupPlacement.h"
#include "module/xaml/XamlHost.h"
#include <Settings.h>

namespace glass {

class StartMenu {
public:
    StartMenu(ElementRegistry& elements, std::function<void()> invalidate);
    ~StartMenu();
    static bool IsRootType(std::wstring_view type);
    HRESULT Apply(const Settings& settings, bool glass = true);
    HRESULT Restore();
    unsigned Count() const {
        return m_surface ? 1 : 0;
    }

private:
    HRESULT Attach(const Element& frame, const Element& panel);
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                       UINT_PTR subclass, DWORD_PTR data);
    ElementRegistry& m_elements;
    std::function<void()> m_invalidate;
    PopupPlacement m_placement;
    Element m_panel;
    XamlHost m_host;
    PropertyStore m_properties;
    std::unique_ptr<PopupGlass> m_surface;
    std::uint64_t m_subscription = 0;
};

}
