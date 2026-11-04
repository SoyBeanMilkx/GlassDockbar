#pragma once

#include "module/elements/PropertyStore.h"
#include "module/xaml/MaterialSurface.h"
#include "module/xaml/PopupPlacement.h"
#include "module/xaml/SizeObserver.h"
#include <Settings.h>

namespace glass {

class OverflowSurface {
public:
    OverflowSurface(ElementRegistry& elements, Element background, std::function<void()> invalidate);
    ~OverflowSurface();
    HRESULT Apply(const Settings& settings);
    HRESULT Restore();
    bool Styled() const {
        return m_properties.Contains(m_background.Id());
    }

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                       UINT_PTR subclass, DWORD_PTR data);
    HRESULT ObserveWindow();
    HRESULT SetBackground(double radius, bool liquid);
    HRESULT ReleaseMaterial();
    ElementRegistry& m_elements;
    Element m_background;
    std::function<void()> m_invalidate;
    MaterialSurface m_material;
    PopupPlacement m_placement;
    PropertyStore m_properties;
    SizeObserver m_size;
    HWND m_window = nullptr;
    HWND m_island = nullptr;
    bool m_observing = false;
    bool m_liquid = false;
    bool m_failed = false;
};

}
